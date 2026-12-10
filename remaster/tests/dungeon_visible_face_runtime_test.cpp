#define REMASTER_WALL_BAND_DIAGNOSTICS 1
#include "../runtime/dungeon_visible_face_runtime.h"
#include "../runtime/lighting_field_cache.h"
#include <cstdlib>
#include <iostream>
#include <memory>
static void need(bool b,const char *s){if(!b){std::cerr<<s<<'\n';std::exit(1);}}
using C=RemasterDungeonFloorContext;
struct Fixture {
 std::array<uint8_t,16384> maps={};std::array<uint8_t,8192> attrs={};std::array<uint8_t,12876> rom={};
 std::array<std::array<C::Placement,4096>,2> tiles={};
 std::array<RemasterDungeonHeightMap,2> heights;
 RemasterFrame frame; C c;
 int axis,flip,bg,plane,down,foot,first;
 Fixture(int axis_,int flip_,int bg_,int plane_):axis(axis_),flip(flip_),bg(bg_),plane(plane_) {
  // Most cases exercise viewport-selected publication/cache, not the static
  // module-07 path. The complete-room case below opts into that path.
  attrs.fill(1);c.verifiedAlttpRom=c.indoors=true;c.module=0;c.roomIndex=7;c.constructedMaps=maps.data();c.collisionAttributes=attrs.data();c.dungeonTemplateData=rom.data();
  frame.width=axis?16:56;frame.height=axis?56:16;frame.profileRomSha256="66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb";
  frame.mainPixels.resize(frame.width*frame.height);frame.scenePixels.resize(frame.mainPixels.size());frame.subPixels.resize(frame.mainPixels.size());
  c.backgroundScrollX=80;c.backgroundScrollY=80;
  down=(flip&(axis?2:1))?-1:1;
  for(auto &m:heights){m.roomIndex=7;m.hasRoomGeometry=m.hasPlaneOffsets=true;m.offsets.fill(255);for(auto &a:m.planeOffsets)a.fill(255);for(auto &a:m.occupiedFloorOwners)a.fill(-1);m.roomDiagnostics=std::make_shared<RemasterRoomDiagnostics>();}
  const int off[2]={axis?0x2e8:0x2c8,axis?0x328:0x308};
  for(int family=0;family<2;family++) {
   for(int t=0;t<2;t++)for(int d=0;d<4;d++){int word=100+family*40+t*4+d;rom[off[family]+2*(t*4+d)]=word;rom[off[family]+2*(t*4+d)+1]=word>>8;}
   const int wordFlip=axis?0x8000:0x4000;
   for(int t=0;t<2;t++)for(int d=0;d<4;d++){int word=(rom[off[family]+2*(t*4+3-d)]|rom[off[family]+2*(t*4+3-d)+1]<<8)^wordFlip;rom[off[family]+16+2*(t*4+d)]=word;rom[off[family]+17+2*(t*4+d)]=word>>8;}
  }
  // Logical bands are ordered high to low; H/V and layer swap change actual
  // final words, raster indexing, support cell and selected source.
  for(int n=0;n<7;n++)for(int t=0;t<2;t++) {
   int depth=down>0?n:6-n,x=10+(axis?t:depth),y=10+(axis?depth:t),cell=y*64+x;
   int layer=n<3?bg:1-bg,word=0;
   if(n<6) {
    int family=n<3?0:1,local=n%3,tcanonical=(flip&(axis?1:2))?1-t:t;
    word=(rom[off[family]+2*(tcanonical*4+local)]|rom[off[family]+2*(tcanonical*4+local)+1]<<8)^((flip&1?0x4000:0)|(flip&2?0x8000:0));
   } else word=300+t;
   int at=(layer?0:8192)+cell*2;maps[at]=word;maps[at+1]=word>>8;
   auto &tile=tiles[layer][cell];tile.tileHash=10000+(word&1023);tile.hasHeight=true;tile.hflip=word&0x4000;tile.vflip=word&0x8000;tile.surface=n<6?C::Surface::Wall:C::Surface::Unknown;
   if(n<6)for(int py=0;py<8;py++)for(int px=0;px<8;px++)tile.height[py*8+px]=7-(axis?py:px);
   RemasterFrameAssetMetadata m;m.tileId={tile.tileHash,1,4};m.hasHeight=true;m.height=tile.height;frame.assetMetadata.push_back(m);
   RemasterFrameTileInstance inst;inst.tileId=m.tileId;inst.source=RemasterSourceType::Background;inst.sourceIndex=layer;inst.tileNumber=word&1023;inst.palette=(word>>10)&7;inst.hFlip=tile.hflip;inst.vFlip=tile.vflip;
   inst.heightOffset=n<6?90:30;frame.tileInstances.push_back(inst);
   heights[layer].offsets[cell]=inst.heightOffset;heights[layer].producerHashes[cell]=tile.tileHash;heights[layer].producerFlips[cell]=tile.hflip|(tile.vflip<<1);
   if(n==6){attrs[plane*4096+cell]=0;heights[layer].planeOffsets[plane][cell]=30;heights[layer].occupiedFloorOwners[plane][cell]=100+plane;
    auto &diag=const_cast<RemasterRoomDiagnostics&>(*heights[layer].roomDiagnostics).cells[plane*4096+cell];diag.planeObserved=true;diag.floorId=100+plane;diag.floorBase=30;if(t==0)foot=cell;}
   if(n==0 && t==0)first=cell;
   for(int py=0;py<8;py++)for(int px=0;px<8;px++) {
    int sx=(x-10)*8+px,sy=(y-10)*8+py,k=(tile.vflip?7-py:py)*8+(tile.hflip?7-px:px),screen=sy*frame.width+sx;
    RemasterFramePixel p{(uint32_t(RemasterSourceType::Background)<<24)|(uint32_t(layer)<<16),uint32_t(frame.tileInstances.size()),uint8_t(k)};
    frame.mainPixels[screen]=frame.scenePixels[screen]=p;
   }
  }
 }
 void run(RemasterVisibleFaceTemplateCache *cache=nullptr){S9xRemasterApplyVisibleDungeonFaces(frame,c,tiles[0].data(),tiles[1].data(),heights[0],heights[1],cache);}
 int baseAt(int cell){int x=(cell%64-10)*8,y=(cell/64-10)*8;return frame.tileInstances[frame.scenePixels[y*frame.width+x].instanceId-1].heightOffset;}
 // Duplicate just one landing wall in the starting BG; unlike the original
 // this placement has a different producer and no continuation in that BG.
 int overlap(int winner,int fault=0) {
  const int step=axis?down*64:down,cell=first+3*step;
  const int alt=bg,original=1-bg;
  auto &t=tiles[alt][cell];t=tiles[original][cell];t.wallTemplateOffset=axis?0x2e8:0x2c8;t.tileHash=19999;
  if(fault==4)t.surface=C::Surface::Obstacle;
  if(fault==6)t.hasHeight=false;
  if(fault==7)for(auto &h:t.height)h*=2; // signed slope mismatch
  const int word=700|(t.hflip?0x4000:0)|(t.vflip?0x8000:0),wordAt=(alt?0:8192)+cell*2;
  maps[wordAt]=word;maps[wordAt+1]=word>>8;
  RemasterFrameAssetMetadata meta;meta.tileId={t.tileHash,1,4};meta.hasHeight=t.hasHeight;meta.height=t.height;
  frame.assetMetadata.push_back(meta);
  RemasterFrameTileInstance inst;inst.tileId=meta.tileId;inst.source=RemasterSourceType::Background;inst.sourceIndex=alt;
  inst.tileNumber=word&1023;inst.hFlip=t.hflip;inst.vFlip=t.vflip;inst.heightOffset=90;
  frame.tileInstances.push_back(inst);heights[alt].offsets[cell]=90;
  for(int n=0;n<2;n++){frame.observedBgPixels[n].resize(frame.mainPixels.size());frame.observedBgDepth[n].resize(frame.mainPixels.size());}
  const int x0=(cell%64-10)*8,y0=(cell/64-10)*8;
  for(int y=0;y<8;y++)for(int x=0;x<8;x++) {
   const int at=(y0+y)*frame.width+x0+x;
   const auto old=frame.scenePixels[at];
   auto peer=old;peer.owner=(uint32_t(RemasterSourceType::Background)<<24)|(uint32_t(alt)<<16);peer.instanceId=frame.tileInstances.size();
   frame.observedBgPixels[original][at]=old;frame.observedBgPixels[alt][at]=peer;
   frame.observedBgDepth[original][at]=winner==original?20:10;
   frame.observedBgDepth[alt][at]=winner==alt?20:10;
   frame.scenePixels[at]=frame.mainPixels[at]=winner==alt?peer:old;
   if(fault==1 && (axis?x:y)==0)frame.observedBgPixels[alt][at]={}; // partial lane evidence
   if(fault==2)frame.observedBgDepth[alt][at]=frame.observedBgDepth[original][at];
   if(fault==3)frame.scenePixels[at]=winner==alt?old:peer; // disagrees with stock
   if(fault==5)frame.observedBgPixels[alt][at].tilePixel^=1; // invalid transformed occurrence
  }
  return cell;
 }
 void authorReliefFloor(){
  for(int cell:{foot,foot+(axis?1:64)}) {
   auto &t=tiles[1-bg][cell];
   // The classifier preserves this role but defers a nonflat floor from the
   // physical flat-plateau graph. No transformed edge is all-zero.
   t.diagnosticAuthoredFloor=true;t.hflip=flip&1;t.vflip=flip&2;
   auto &hi=heights[1-bg];hi.producerFlips[cell]=flip;
   const int at=((1-bg)?0:8192)+cell*2;maps[at+1]|=(flip&1?0x40:0)|(flip&2?0x80:0);
   for(int y=0;y<8;y++)for(int x=0;x<8;x++)t.height[y*8+x]=(x+y)&1;
   for(auto &m:frame.assetMetadata)if(m.tileId.hash==t.tileHash){m.height=t.height;m.tileRole=RemasterTileRole::Floor;}
   const int x0=(cell%64-10)*8,y0=(cell/64-10)*8;
   for(int y=0;y<8;y++)for(int x=0;x<8;x++) {
    const int at=(y0+y)*frame.width+x0+x;auto &p=frame.scenePixels[at];auto &i=frame.tileInstances[p.instanceId-1];
    i.hFlip=t.hflip;i.vFlip=t.vflip;p.tilePixel=(t.vflip?7-y:y)*8+(t.hflip?7-x:x);frame.mainPixels[at]=p;
   }
  }
 }
};
static void checkTileFold() {
 using namespace S9xRemasterVisibleFace;
 using S=RemasterVisualClaimStatus;
 const int center=13*64+13,off=0xce6;
 for(int variant=0;variant<5;variant++) {
  auto f=std::make_unique<Fixture>(0,0,0,0);
  f->frame={};f->frame.width=f->frame.height=64;
  f->frame.mainPixels.resize(4096);f->frame.scenePixels.resize(4096);
  f->maps.fill(0);f->rom.fill(0);f->attrs.fill(1);
  for(auto &bg:f->tiles)bg.fill({});
  auto place=[&](int x,int y,int word,int axis,int plane=-1,int owner=-1,int base=0) {
   const int cell=y*64+x;
   f->maps[8192+2*cell]=word;f->maps[8193+2*cell]=word>>8;
   auto &t=f->tiles[0][cell];t.tileHash=20000+word;t.hasHeight=true;
   t.surface=axis>=0?C::Surface::Wall:C::Surface::Unknown;
   if(axis>=0)t.wallTemplateOffset=off;
   for(int py=0;py<8;py++)for(int px=0;px<8;px++)
    t.height[py*8+px]=axis==0?py:axis==1?px:axis==2?std::min(px,py)+(px==4 && py==4?4:0):0;
   auto &m=f->heights[0];m.offsets[cell]=axis>=0?90:base;
   if(plane>=0) {
    m.planeOffsets[plane][cell]=base;m.occupiedFloorOwners[plane][cell]=owner;
    f->attrs[plane*4096+cell]=0;
    auto &d=const_cast<RemasterRoomDiagnostics&>(*m.roomDiagnostics).cells[plane*4096+cell];
    d.floorId=owner;d.floorBase=base;d.planeObserved=true;
   }
   RemasterFrameAssetMetadata meta;meta.tileId={t.tileHash,1,4};meta.hasHeight=true;meta.height=t.height;
   f->frame.assetMetadata.push_back(meta);
   RemasterFrameTileInstance inst;inst.tileId=meta.tileId;inst.source=RemasterSourceType::Background;inst.tileNumber=word;
   inst.heightOffset=m.offsets[cell];f->frame.tileInstances.push_back(inst);
   for(int py=0;py<8;py++)for(int px=0;px<8;px++) {
    const int at=((y-10)*8+py)*64+(x-10)*8+px;
    f->frame.scenePixels[at]=f->frame.mainPixels[at]={0x02000000,uint32_t(f->frame.tileInstances.size()),uint8_t(8*py+px)};
   }
  };
  auto word=[](int x,int y){return 200+4*(x-11)+y-11;};
  for(int x=11;x<15;x++)for(int y=11;y<15;y++)f->rom[off+2*(word(x,y)-200)]=word(x,y);
  // The x=11 column has no surviving wall words, but both 3-word
  // strips through the fold (13,13) survive. Both source owners are real
  // and their resolved support identities must remain separate.
  for(const int x:{13,14})for(const int y:{12,13})if(x!=13 || y!=13)place(x,y,word(x,y),0);
  for(const int x:{12,13})for(const int y:{13,14})if(x!=13 || y!=13)place(x,y,word(x,y),1);
  place(13,13,word(13,13),2);
  place(13,11,300,-1,1,10,0);
  place(11,13,301,-1,variant==2?0:1,20,variant==1?8:0);
  if(variant==3)f->maps[8192+2*(center+64)]^=1;
  if(variant==4)f->tiles[0][center].hasHeight=false;
  auto cache=std::make_unique<RemasterVisibleFaceTemplateCache>();f->run(cache.get());
  const auto &cells=cache->solved->cells[0];const auto &r=cache->result[0];
  if(variant<=2) {
   need(cells[center-64].status==S::Solved && cells[center-1].status==S::Solved &&
    cells[center-64].component!=cells[center-1].component && r[center-64].owner==10 && r[center-1].owner==20,
    "terminal fold does not merge arms or transfer their floor owners");
  }
  if(variant==0)need(cells[center].status==S::Solved && r[center].owner==-1 && r[center].plane==1 && f->baseAt(center)==8,
   "two uphill and two tangent votes agree on the partially overwritten fold");
  else if(variant<=2)need(cells[center].status==S::Conflict && f->baseAt(center)==90,"incompatible fold bases or planes do not publish");
  else need(cells[center].status!=S::Solved,"overwritten proof or missing source cannot publish a folded member");
 }
 Region flat;flat.established=true;
 const auto s=solve({flat,flat},{{0,1,1,1,0,false,255,8}},{{0,0,0,0,true}});
 need(s.status[0]==Status::Conflict && s.status[1]==Status::Conflict,"explicit deltas cannot create diagonal graph moves");
}
int main(){
 if(const char *mode=std::getenv("S9X_REMASTER_EXPERIMENTAL_TILE_WALLS");mode && std::string(mode)=="1") {
  for(int axis=0;axis<2;axis++)for(int flip=0;flip<4;flip++)for(int bg=0;bg<2;bg++) {
   auto f=std::make_unique<Fixture>(axis,flip,bg,axis);
   const int step=axis?f->down*64:f->down,tangent=axis?1:64;
   // Distinct per-lane origins, internal reversals and nonzero wall feet.
   // No selected channel is replaced or flattened by the placement solve.
   for(int band=0;band<6;band++)for(int lane=0;lane<2;lane++) {
    auto &t=f->tiles[band<3?bg:1-bg][f->first+band*step+lane*tangent];
    for(int k=0;k<64;k++)t.height[k]+=1+lane*2+((k*3+band)%5);
    for(auto &m:f->frame.assetMetadata)if(m.tileId.hash==t.tileHash)m.height=t.height;
   }
   const auto unmodified=f->frame;
   auto cache=std::make_unique<RemasterVisibleFaceTemplateCache>();
   f->run(cache.get());
   need(f->baseAt(f->first)==70,"tile steps cross both flipped ROM sections despite jagged relief");
   RemasterLightingFieldCache field;field.update(f->frame,true);
   for(int band=0;band<6;band++)for(int lane=0;lane<2;lane++) {
    const int cell=f->first+band*step+lane*tangent,base=30+(5-band)*8;
    const size_t at=(cell/64-10)*8*f->frame.width+(cell%64-10)*8;
    const auto &px=f->frame.scenePixels[at];const auto &i=f->frame.tileInstances[px.instanceId-1];
    const auto &tile=f->tiles[band<3?bg:1-bg][cell];
    need(i.visualClaim.published && i.heightOffset==base && f->frame.mainPixels[at].owner==unmodified.mainPixels[at].owner &&
      std::abs(field.height[at*2]*255-(base+tile.height[px.tilePixel]))<.001f,"signed placement base plus unchanged local art reaches scene/CPU");
   }
   f->frame=unmodified;f->run(cache.get());
   need(cache->preparationHits==1 && f->baseAt(f->first)==70,"tile-step cache reuses the published solution");
   const int second=f->foot+tangent;
   auto &h=f->heights[1-bg];
   h.occupiedFloorOwners[axis][second]++;
   const_cast<RemasterRoomDiagnostics&>(*h.roomDiagnostics).cells[axis*4096+second].floorId++;
   f->frame=unmodified;f->run(cache.get());
   need(f->baseAt(f->first)==90,"equal-base competing floor owners still veto a shared component");
  }
  checkTileFold();
  for(int fault=0;fault<4;fault++) {
   auto f=std::make_unique<Fixture>(0,0,0,0);
   auto cache=std::make_unique<RemasterVisibleFaceTemplateCache>();
   const int last=f->foot-1;
   if(fault==1)for(int plane=0;plane<2;plane++)for(int cell:{f->first+3,f->first+3+64})f->attrs[plane*4096+cell]=0xff;
   if(fault==2)for(int cell:{last,last+64})f->tiles[1][cell].diagonalHeightPreview=true;
   if(fault==3)for(int cell:{last,last+64})f->tiles[1][cell].hasHeight=false;
   f->run(cache.get());
   need(f->baseAt(f->first)==(fault?90:70),"unproved BG hand-off, diagonal previews and missing height cannot relay a floor datum");
   // No cross-BG edge without structural continuity, even with exact ROM
   // geometry and the raster occurrences unchanged.
   if(fault==1)
    need(cache->solved->cells[0][f->first].status==RemasterVisualClaimStatus::Unanchored,
     "tile steps require structural continuity for cross-BG hand-off");
  }
  std::cout<<"PASS experimental tile-offset visible walls\n";
  return 0;
 }
 {
  using namespace S9xRemasterVisibleFace;
  Region established;established.established=true;
  const std::vector<Region> regions(2,established);
  const std::vector<DatumContact> seam={{0,1,8}};
  std::vector<RemasterVisibleWallAnchor> anchors={{0,0,10,20,true},{1,1,11,21,true}};
  const auto joined=[](size_t){return 0;};
  const auto ordinary=[](size_t){return false;};
  const auto agreed=solve(regions,{},{{0,0,0,0},{1,0,0,8}},seam);
  need(S9xRemasterAgreeingWallAnchors(agreed,anchors,joined,ordinary)[0],"independent agreeing wall contacts rejected");
  const auto unequal=solve(regions,{},{{0,0,0,0},{1,0,0,9}},seam);
  need(!S9xRemasterAgreeingWallAnchors(unequal,anchors,joined,ordinary)[0],"unequal wall datums accepted");
  const auto disconnected=solve(regions,{},{{0,0,0,0},{1,0,0,8}});
  need(!S9xRemasterAgreeingWallAnchors(disconnected,anchors,joined,ordinary)[0],"ownership-only join accepted");
  need(!S9xRemasterAgreeingWallAnchors(agreed,anchors,joined,[](size_t n){return n==1;})[0],"mixed ownership extended to frame");
  anchors[1].qualified=false;
  need(!S9xRemasterAgreeingWallAnchors(agreed,anchors,joined,ordinary)[0],"unqualified wall contact accepted");
  anchors[1]={0,1,11,21,true};
  need(!S9xRemasterAgreeingWallAnchors(agreed,anchors,joined,ordinary)[0],"two gameplay planes accepted at one wall foot");
 }
 for(int axis=0;axis<2;axis++)for(int flip=0;flip<4;flip++)for(int bg=0;bg<2;bg++) {
  RemasterVisibleFaceTemplateCache cache;
  for(int state=0;state<13;state++) {
   auto f=std::make_unique<Fixture>(axis,flip,bg,axis);
   const int winner=(state==0 || state==10 || state==11 || state==12)?1-bg:bg;
   const int fault=state>=2 && state<=8?state-1:0;
   const int cell=f->overlap(winner,fault),source=cell-(axis?f->down*64:f->down);
   if(state==9) { // Evidence solely on the subscreen is not comparable to main.
    for(int n=0;n<2;n++){f->frame.observedBgPixels[n].swap(f->frame.observedBgPixels[n+2]);f->frame.observedBgDepth[n].swap(f->frame.observedBgDepth[n+2]);}
   }
   if(state==11) for(size_t at=0;at<f->frame.mainPixels.size();at++) {
    // Change only ordering evidence between otherwise equal cached inputs.
    if(f->frame.observedBgDepth[bg][at])f->frame.observedBgDepth[bg][at]=20;
   }
   if(state==12) { // Room geometry remains present but the destination leaves the viewport.
    if(axis)f->c.backgroundScrollY+=64;else f->c.backgroundScrollX+=64;
   }
   const auto misses=cache.preparationMisses;
   f->run(&cache);
   const auto count=[&](int layer,bool admitted) {
    return std::count_if(cache.diagnosticClaims.begin(),cache.diagnosticClaims.end(),[&](const auto &c){
     return cache.diagnosticCells[c.edge.a]==std::make_pair(bg,source) &&
      cache.diagnosticCells[c.edge.b]==std::make_pair(layer,cell) && c.admitted==admitted && c.edge.step==-1;
    });
   };
   const bool ordered=state==0 || state==1 || state==10;
   const bool alternative=fault!=4 && fault!=6 && fault!=7;
   need(count(1-bg,true)==(!ordered || winner==1-bg),"proved ordering must prune only the losing wall continuation");
   need(count(bg,true)==(alternative && (!ordered || winner==bg)),"competition must not discard a sole or ambiguously ordered wall");
   if(state==11)need(cache.preparationMisses==misses+1,"observed depth-only change invalidates visual solution reuse");
   if(!ordered && alternative) {
    const auto n=std::count_if(cache.diagnosticClaims.begin(),cache.diagnosticClaims.end(),[&](const auto &c){
     return cache.diagnosticCells[c.edge.a]==std::make_pair(bg,source) &&
      cache.diagnosticCells[c.edge.b].second==cell && c.reason==9 && c.admitted;
    });
    need(n==2,"unobserved or ambiguous ordering remains explicitly unknown");
   }
   if(alternative)need(cache.solved->cells[bg][cell].component>=0,"the alternate wall survives as an independent graph node");
   if(state==0 || state==10 || fault==4 || fault==6 || fault==7) {
    need(f->baseAt(f->first)==70,"selected graph preserves the signed cross-BG wall datum");
    RemasterLightingFieldCache field;field.update(f->frame,true);
    const int x=(f->first%64-10)*8,y=(f->first/64-10)*8;
    const auto &px=f->frame.scenePixels[y*f->frame.width+x];
    const auto &i=f->frame.tileInstances[px.instanceId-1];
    need(i.visualClaim.published && std::abs(field.height[(y*f->frame.width+x)*2]*255-(70+f->tiles[bg][f->first].height[px.tilePixel]))<.001f,
     "actual scene and CPU field receive the signed solved wall, not just the diagnostic graph");
   }
  }
 }
  { // Full-room recognition is independent of the selected camera. Cache a
    // second offscreen section too, not a camera-visible ownership winner.
   RemasterVisibleFaceTemplateCache cache;
   auto a=std::make_unique<Fixture>(0,0,0,0);a->run(&cache);
   auto b=std::make_unique<Fixture>(0,0,0,0);b->c.backgroundScrollX+=8;b->run(&cache);
#ifdef REMASTER_VISIBLE_ROOM_CANDIDATES
   need(cache.modelBuilds==1 && cache.modelHits==1,"camera motion reuses complete-room candidate recognition");
   b=std::make_unique<Fixture>(0,0,0,0);b->tiles[1][4095].height.fill(2);b->run(&cache);
   need(cache.modelBuilds==2,"offscreen local source edit invalidates room model");
   b=std::make_unique<Fixture>(0,0,0,0);b->run(&cache);
   need(cache.modelBuilds==3,"switchback rebuilds changed local source");
#else
   need(false,"FAIL complete-room candidate recognition reruns on every camera");
#endif
  }
 for(int axis=0;axis<2;axis++)for(int flip=0;flip<4;flip++)for(int bg=0;bg<2;bg++)for(int plane=0;plane<2;plane++) {
  auto f=std::make_unique<Fixture>(axis,flip,bg,plane);const auto before=f->heights[bg].planeOffsets;f->run();
  need(f->baseAt(f->first)==70,"high band receives occupied-floor visual base");
  int second=f->first+(axis?f->down*64:f->down);
  need(f->baseAt(second)==62,"exposed two-BG face anchored to exact occupied floor");
  need(f->baseAt(f->foot)==30,"visible floor unchanged");need(f->heights[bg].planeOffsets==before,"physical planes unchanged");
  RemasterLightingFieldCache cpu;cpu.update(f->frame,true);int x=(second%64-10)*8,y=(second/64-10)*8;need(cpu.height[(y*f->frame.width+x)*2]>0,"selected CPU geometry receives solved visual occurrence");
  auto relief=std::make_unique<Fixture>(axis,flip,bg,plane);relief->authorReliefFloor();
  const auto physical=relief->heights[1-bg].planeOffsets;relief->run();
  need(relief->baseAt(second)==62 && relief->baseAt(relief->foot)==30,"nonflat authored floor anchors from its occupied base, not contact pixels");
  need(relief->heights[1-bg].planeOffsets==physical,"visual anchoring leaves both physical planes unchanged");
  RemasterLightingFieldCache reliefCpu;reliefCpu.update(relief->frame,true);
  const auto fx=(relief->foot%64-10)*8,fy=(relief->foot/64-10)*8;
  for(int k=0;k<2;k++)need(std::abs(reliefCpu.height[(fy*relief->frame.width+fx+k)*2]*255-(30+((flip&1)^!!(flip&2)^k)))<.001f,"authored relief and zeros survive CPU height projection");
  auto ambiguous=std::make_unique<Fixture>(axis,flip,bg,plane);ambiguous->authorReliefFloor();int floorLayer=1-bg;
  for(int cell:{ambiguous->foot,ambiguous->foot+(axis?1:64)}) {
   ambiguous->attrs[(1-plane)*4096+cell]=0;ambiguous->heights[floorLayer].occupiedFloorOwners[1-plane][cell]=555;
   ambiguous->heights[floorLayer].planeOffsets[1-plane][cell]=30;
    auto &d=const_cast<RemasterRoomDiagnostics&>(*ambiguous->heights[floorLayer].roomDiagnostics).cells[(1-plane)*4096+cell];d.planeObserved=true;d.floorId=555;d.floorBase=30;
  }
  ambiguous->run();need(ambiguous->baseAt(second)==90,"distinct plane/owner cannot select even equal bases");
  for(int denied=0;denied<8;denied++) {
   auto negative=std::make_unique<Fixture>(axis,flip,bg,plane);negative->authorReliefFloor();
   auto &m=negative->heights[floorLayer];
   for(int cell:{negative->foot,negative->foot+(axis?1:64)}) {
    auto &t=negative->tiles[floorLayer][cell];auto &d=const_cast<RemasterRoomDiagnostics&>(*m.roomDiagnostics).cells[plane*4096+cell];
    if(denied==0)d.heightConflict=true;
    if(denied==1)m.occupiedFloorOwners[plane][cell]=-1;
    if(denied==2)t.diagnosticAuthoredFloor=false;
    if(denied==3)t.stairSourceAmbiguous=true;
    if(denied==4){t.hasHeight=false;for(auto &a:negative->frame.assetMetadata)if(a.tileId.hash==t.tileHash)a.hasHeight=false;}
    if(denied==5)m.producerFlips[cell]^=1;
    if(denied==6)m.producerOwnedStair[cell]=true;
    if(denied==7)t.authoredFloorContextDependent=true;
   }
   negative->run();need(negative->baseAt(second)==90,"nonflat relief is not an anchor without conflict-free owned ordinary floor evidence");
  }
  auto blocked=std::make_unique<Fixture>(axis,flip,bg,plane);for(int cell:{blocked->foot,blocked->foot+(axis?1:64)})blocked->attrs[plane*4096+cell]=1;blocked->run();need(blocked->baseAt(second)==90,"collision blocker denies floor owner");
  auto overwritten=std::make_unique<Fixture>(axis,flip,bg,plane);int at=(bg?0:8192)+2*second;overwritten->maps[at]^=1;overwritten->run();need(overwritten->baseAt(second)==90,"changed ROM footprint denies visual publication");
  auto unexposed=std::make_unique<Fixture>(axis,flip,bg,plane);
  for(int t=0;t<2;t++)for(int k=0;k<8;k++) {
   int cell=unexposed->foot+(axis?t:t*64),x=(cell%64-10)*8,y=(cell/64-10)*8;
   int at=(y+(axis?(unexposed->down>0?0:7):k))*unexposed->frame.width+x+(axis?k:(unexposed->down>0?0:7));
   unexposed->frame.mainPixels[at]={};unexposed->frame.scenePixels[at]={};
  }
   unexposed->run();need(unexposed->baseAt(second)==62,"complete occupied map floor anchors even with unobserved raster edge");
  auto sameArt=std::make_unique<Fixture>(axis,flip,bg,plane);
  for(int cell:{sameArt->foot,sameArt->foot+(axis?1:64)}) {
   sameArt->heights[floorLayer].planeOffsets[plane][cell]=55;sameArt->heights[floorLayer].offsets[cell]=55;
   const_cast<RemasterRoomDiagnostics&>(*sameArt->heights[floorLayer].roomDiagnostics).cells[plane*4096+cell].floorBase=55;
   for(size_t k=0;k<sameArt->frame.scenePixels.size();k++){const auto &p=sameArt->frame.scenePixels[k];if(p.instanceId && sameArt->frame.tileInstances[p.instanceId-1].sourceIndex==floorLayer) {
    int xx=(sameArt->c.backgroundScrollX+k%sameArt->frame.width)&511,yy=(sameArt->c.backgroundScrollY+k/sameArt->frame.width)&511;
    if(yy/8*64+xx/8==cell)sameArt->frame.tileInstances[p.instanceId-1].heightOffset=55;
   }}
  }
  sameArt->run();need(sameArt->baseAt(second)==87 && sameArt->baseAt(sameArt->foot)==55,"same artwork follows its own occupied floor, not max or nearby datum");
  auto hidden=std::make_unique<Fixture>(axis,flip,bg,plane);
  for(int cell:{hidden->foot,hidden->foot+(axis?1:64)})hidden->heights[floorLayer].planeOffsets[plane][cell]=55;
  hidden->run();need(hidden->baseAt(second)==90,"hidden occupied plane cannot claim a differently based selected floor");
 }
 if(S9xRemasterStaticRoomEnabled()) {
  RemasterVisibleFaceTemplateCache cache;
  auto f=std::make_unique<Fixture>(1,3,1,0);f->authorReliefFloor();f->c.module=7;
  f->run(&cache);
  need(cache.staticRoomValid && cache.solved && cache.solved->cells[1][f->first].base==70 &&
   cache.solved->cells[1][f->first].status==RemasterVisualClaimStatus::Solved,
   "static complete-room graph also anchors to the occupied base");
 }
  // A selected flat relief is not necessarily the support datum. A raised
  // authored sheet touching a wall may be another object/overpass; until an
  // independent contact identifies it, only zero-local physical support is
  // admitted. Zero is data, not an absent source.
  auto raised=std::make_unique<Fixture>(0,0,0,0);
  for(int cell:{raised->foot,raised->foot+64}) {
   auto &t=raised->tiles[1][cell];t.height.fill(4);
   for(auto &m:raised->frame.assetMetadata)if(m.tileId.hash==t.tileHash)m.height=t.height;
  }
  raised->run();need(raised->baseAt(raised->first)==90,"nonzero local floor sheet is not a proven support datum");
  auto fallback=std::make_unique<Fixture>(0,0,0,0);
  RemasterFrameTileInstance cover;cover.source=RemasterSourceType::Background;cover.sourceIndex=0;cover.tileId={999999,1,4};
  fallback->frame.tileInstances.push_back(cover);
  for(int cell:{fallback->foot,fallback->foot+64}) {
   int x=(cell%64-10)*8,y=(cell/64-10)*8;
   for(int k=0;k<8;k++)fallback->frame.mainPixels[(y+k)*fallback->frame.width+x]={uint32_t(RemasterSourceType::Background)<<24,uint32_t(fallback->frame.tileInstances.size()),uint8_t(k*8)};
  }
   fallback->run();need(fallback->baseAt(fallback->first)==70,"complete occupied map floor anchors independently of channel fallback exposure");
  auto clipped=std::make_unique<Fixture>(0,0,0,0);
  // Keep only the downhill edge of the first band; chain/floor stay observed.
  for(size_t at=0;at<clipped->frame.mainPixels.size();at++) {
   auto px=clipped->frame.mainPixels[at];
   if(px.instanceId && clipped->frame.tileInstances[px.instanceId-1].heightOffset==90 && at%clipped->frame.width<8 && at%clipped->frame.width%8!=7)
    clipped->frame.mainPixels[at]=clipped->frame.scenePixels[at]={};
  }
  clipped->run();
  for(const auto &px:clipped->frame.scenePixels)if(px.instanceId)
    need(clipped->frame.tileInstances[px.instanceId-1].heightOffset!=90,"complete assembly proves clipped face without camera edge admission");
  // Warm the only persistent cache (exact ROM/map sections), then independently
  // mutate every frame-local dependency. Compare against an uncached consumer;
  // restore the raster between calls, as actual BeginFrame does.
  for(int mutation=0;mutation<12;mutation++) {
   RemasterVisibleFaceTemplateCache cache;
   auto warm=std::make_unique<Fixture>(0,0,0,0);warm->run(&cache);
   auto a=std::make_unique<Fixture>(0,0,0,0),b=std::make_unique<Fixture>(0,0,0,0);
   for(auto *f:{a.get(),b.get()}) {
    int cell=f->foot;
    if(mutation==0)f->maps[8192+f->first*2]^=1;
    if(mutation==1)f->rom[0x2c8]^=1;
    if(mutation==2)for(auto &m:f->frame.assetMetadata)m.hasHeight=false;
    if(mutation==3)f->tiles[0][f->first].tileHash++;
    if(mutation==4)f->tiles[0][f->first].hflip=true;
    if(mutation==5)for(auto &px:f->frame.mainPixels)px={};
    if(mutation==6)f->attrs.fill(1);
    if(mutation==7)for(auto &p:f->heights[1].occupiedFloorOwners)p.fill(-1);
    if(mutation==8)for(auto &p:f->heights[1].planeOffsets)p.fill(255);
    if(mutation==9)for(auto &inst:f->frame.tileInstances)inst.hasPlacementHeight=true;
    if(mutation==10)for(auto &d:const_cast<RemasterRoomDiagnostics&>(*f->heights[1].roomDiagnostics).cells)d.heightConflict=true;
    if(mutation==11) {f->c.backgroundScrollX++;f->tiles[1][cell].height.fill(0);}
    RemasterFrameChannelResolver resolver(f->frame);
    for(size_t k=0;k<f->frame.mainPixels.size();k++) {
     const auto full=resolver.select(f->frame,k),height=resolver.selectHeight(f->frame,k);
     need(full.visible.instanceId==height.visible.instanceId && full.donors[0].instanceId==height.donors[0].instanceId && full.donors[0].tilePixel==height.donors[0].tilePixel,"height-only selector preserves production channel policy");
    }
   }
   a->run(&cache);b->run();
   need(a->frame.scenePixels.size()==b->frame.scenePixels.size(),"same exposure size");
   for(size_t k=0;k<a->frame.scenePixels.size();k++) {
    auto x=a->frame.scenePixels[k],y=b->frame.scenePixels[k];
    need(x.instanceId==y.instanceId && x.tilePixel==y.tilePixel,"all dependency mutations cached/uncached identity parity");
   }
   need(a->baseAt(a->first)==b->baseAt(b->first),"all dependency mutations cached/uncached base parity");
  }
   std::cout<<"PASS real two-BG exposed owner adapter, both axes/HV/BGs/planes and negative cases\n";
   return 0;
}
