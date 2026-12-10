// Default EndFrame (including ROM-word classification and physical support),
// not the synthetic 512x1024 plates or a solver-only competition witness.
#include "../runtime/remaster.h"
#include "../runtime/inspector_height.h"
#include "../runtime/lighting_field_cache.h"
#include <iostream>

uint32_t *S9xRemasterCurrentOwners=nullptr;
uint32_t S9xRemasterCurrentOwner=REMASTER_OWNER_UNSUPPORTED;
static void need(bool ok,const char *message) {if(!ok){std::cerr<<message<<'\n';std::exit(1);}}

struct Room {
 RemasterDungeonFloorContext c;
 RemasterProfile profile;
 std::array<uint8_t,16384> maps={};
 std::array<uint8_t,8192> attrs;
 std::array<uint8_t,65536> gfx={};
 std::array<uint8_t,12876> rom;
 std::array<RemasterTileContentId,16> ids={};
 static constexpr int width=80,height=40,x0=64,y0=64;
 static constexpr int row=10*64,source=row+11,overlap=row+12;
 Room() {
  attrs.fill(0xff);rom.fill(0xff);
  c.verifiedAlttpRom=c.indoors=true;c.module=7;c.roomIndex=7;
  c.constructedMaps=maps.data();c.collisionAttributes=attrs.data();c.graphics=gfx.data();c.dungeonTemplateData=rom.data();
  c.backgroundScrollX=x0;c.backgroundScrollY=y0;c.linkX=15*8;c.linkY=10*8;
  c.bg1GraphicsBase=0;
  profile.schemaVersion=34;profile.romSha256="66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb";
  profile.upperFloorHeight=24;
  for(int n=1;n<=7;n++) {
   uint8_t ink[64];std::fill_n(ink,64,n);
   for(int y=0;y<8;y++)for(int b=0;b<4;b++)if(n&(1<<b))gfx[n*32+b/2*16+y*2+b%2]=255;
   ids[n]={S9xRemasterHashTile(4,ink),1,4};auto &a=profile.assets[ids[n]];
   a.tileId=ids[n];a.hasHeight=true;a.tileRole=n==7?RemasterTileRole::Floor:RemasterTileRole::Wall;
   if(n!=7)for(int k=0;k<64;k++)a.height[k]=7-k%8;
  }
  for(int k=0;k<3;k++) {
   rom[0x2c8+2*k]=1+k;rom[0x2c9+2*k]=0;
   rom[0x2c8+8+2*k]=4+k;rom[0x2c9+8+2*k]=0;
   put(0,row+10+k,1+k);put(1,row+12+k,4+k);
  }
  // One shared solid usage at 11->12. No cross-BG hand-off at 12->13.
  for(int x=10;x<=12;x++)attrs[row+x]=1;
  for(int x=13;x<=14;x++)attrs[4096+row+x]=1;
  for(int y=9;y<=11;y++)for(int x=15;x<=16;x++) {
   attrs[4096+y*64+x]=0;put(1,y*64+x,7);
  }
  c.linkPlane=1;
 }
 void put(int bg,int cell,int word) {int at=(bg?0:8192)+cell*2;maps[at]=word;maps[at+1]=word>>8;}
 size_t at(int cell,int x=0,int y=0) const {return (cell/64*8+y-c.backgroundScrollY)*width+cell%64*8+x-c.backgroundScrollX;}
 std::unique_ptr<RemasterFrame> render(int front,bool unknown=false,bool aligned=true,int split=-1,int fault=0) {
  auto &s=S9xRemasterState();S9xRemasterBeginFrame(width*height,width,width,height);
  s.scenePixels.assign(width*height,{uint32_t(RemasterSourceType::Backdrop)<<24,0,0xff});s.sceneRgb.assign(width*height,0);
  for(int bg=0;bg<2;bg++)for(int cell=0;cell<4096;cell++) {
   const int n=maps[(bg?0:8192)+cell*2];if(!n)continue;
   const int sx=cell%64*8-c.backgroundScrollX,sy=cell/64*8-c.backgroundScrollY;
   if(sx<0 || sy<0 || sx+8>width || sy+8>height)continue;
   RemasterFrameTileInstance i;i.source=RemasterSourceType::Background;i.sourceIndex=bg;i.tileId=ids[n];i.tileNumber=n;
   s.tileInstances.push_back(i);
   auto &t=s.observedTiles[i.tileId.hash];t.hash=i.tileId.hash;t.bitDepth=4;std::fill_n(t.indices,64,n);
   for(int y=0;y<8;y++)for(int x=0;x<8;x++) {
    const auto pos=at(cell,x,y);const RemasterFramePixel p{0x02000000u|(uint32_t(bg)<<16),uint32_t(s.tileInstances.size()),uint8_t(y*8+x)};
    if(split>=0 && bg!=front && cell==overlap) {
     const int pass=2+bg;s.observedBgPixels[pass][pos]=p;s.observedBgDepth[pass][pos]=90;
     s.subOwners[pos]=p.owner;s.subInstanceIds[pos]=p.instanceId;s.subTilePixels[pos]=p.tilePixel;
     if(cell==overlap && !x && !y) {
      if(fault==1)s.subTilePixels[pos]^=1;
      if(fault==2){s.observedBgPixels[bg][pos]=p;s.observedBgDepth[bg][pos]=90;}
     }
     continue;
    }
    s.observedBgPixels[bg][pos]=p;s.observedBgDepth[bg][pos]=bg==front?30:20;
    if(cell==overlap && unknown && !x && !y)s.observedBgDepth[bg][pos]=0;
    if(s.mainInstanceIds[pos] && bg!=front)continue;
    s.mainOwners[pos]=p.owner;s.mainInstanceIds[pos]=p.instanceId;s.mainTilePixels[pos]=p.tilePixel;s.scenePixels[pos]=p;
   }
  }
  if(split>=0 && (fault==3 || fault==4)) {
   auto pos=at(overlap); const auto rear=s.observedBgPixels[2+1-front][pos];
   if(fault==3)s.scenePixels[pos]=rear;
   else {s.mainOwners[pos]=rear.owner;s.mainInstanceIds[pos]=rear.instanceId;s.mainTilePixels[pos]=rear.tilePixel;}
  }
  auto out=std::make_unique<RemasterFrame>();std::vector<uint16_t> rgb(width*height);
  S9xRemasterEndFrame(rgb.data(),width,width,height,out.get(),&c,nullptr,nullptr,0,nullptr,
   nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,0,nullptr,aligned
#ifndef WALL_ORDER_STARTUP_REGRESSION
   ,fault==5?-1:split
#endif
   );
  return out;
 }
};

static void checkSplit(bool stat) {
 if(stat)unsetenv("S9X_REMASTER_STATIC_ROOM");else setenv("S9X_REMASTER_STATIC_ROOM","0",1);
 auto r=std::make_unique<Room>();S9xRemasterSetProfile(r->profile);S9xRemasterInvalidateDungeonContinuity();
 RemasterLightingFieldCache cpu;
 for(int fault:{0,1,2,3,4,5,0,6,7,0}) {
  const int front=fault==6?1:0;
  auto f=r->render(front,false,fault!=7,front,fault);
  const auto at=r->at(Room::source);const auto &p=f->scenePixels.at(at);
  const auto &i=f->tileInstances.at(p.instanceId-1);
  cpu.update(*f,true);
  const int want=fault==0?7:31;
  std::cout<<"split static="<<stat<<" front="<<front<<" fault="<<fault<<" cpu="<<cpu.height[2*at]*255<<std::endl;
  need(std::abs(cpu.height[2*at]*255-want)<.001f && i.heightOffset==want-7,
   "split-pass EndFrame did not publish the required signed height");
  need(p.owner==0x02000000u,"split-pass ordering changed scene ownership");
  if(!stat) {
   const auto &cache=*S9xRemasterState().visibleFaceTemplateCache;
   need(cache.solved->ordering.size()==1 && cache.solved->ordering[0]==(fault==0?0:fault==6?1:-1),
    "nonstatic cached winner did not follow split-pass evidence");
  } else if(fault==6) {
   const auto &rear=f->subPixels.at(r->at(Room::overlap));
   const auto &wall=f->tileInstances.at(rear.instanceId-1);
   need(rear.owner==0x02000000u && wall.visualClaim.status==RemasterVisualClaimStatus::Unanchored &&
    !wall.visualClaim.published,"opposite split assignment did not disconnect the rear branch");
  }
 }
 r->put(0,Room::row+9,1);r->put(0,Room::row+10,2);r->put(0,Room::source,3);
 r->attrs[Room::row+9]=1;r->put(0,Room::overlap,7);
 auto f=r->render(0,false,true,0);cpu.update(*f,true);
 need(std::abs(cpu.height[2*r->at(Room::source)]*255-31)<.001f &&
  f->scenePixels[r->at(Room::overlap)].owner==0x02000000u,"sole wall under main floor lost its elevated source or changed the floor owner");
 unsetenv("S9X_REMASTER_STATIC_ROOM");
}

static void checkNonstaticEligibility() {
 setenv("S9X_REMASTER_STATIC_ROOM","0",1);
 auto r=std::make_unique<Room>();
 S9xRemasterSetProfile(r->profile);S9xRemasterInvalidateDungeonContinuity();
 auto &s=S9xRemasterState();
 // Keep both occurrence buffers and the selected scene fixed. Only the
 // attestation, layer-view gate, or one required depth lane changes.
 struct Round {bool aligned,missingDepth,isolated;int order,delta;};
 const Round rounds[]={{true,false,false,0,1},{false,false,false,-1,1},
  {false,true,false,-1,0},{true,true,false,-1,0},{true,false,false,0,1},
  {true,true,false,-1,1},{true,false,false,0,1},{true,false,true,-1,1},
  {true,false,false,0,1},{true,false,false,0,0}};
 for(const auto &round:rounds) {
  s.requestedLayerView.store(round.isolated?1:0);
  const auto misses=s.visibleFaceTemplateCache?s.visibleFaceTemplateCache->preparationMisses:0;
  auto f=r->render(0,round.missingDepth,round.aligned);
  const auto &cache=s.visibleFaceTemplateCache;
  need(cache && cache->solved && cache->solved->ordering.size()==1,"nonstatic EndFrame competition unavailable");
  std::cout<<"nonstatic aligned="<<round.aligned<<" depthMissing="<<round.missingDepth<<" isolated="<<round.isolated
   <<" order="<<int(cache->solved->ordering[0])<<" misses="<<cache->preparationMisses<<std::endl;
  need(cache->solved->ordering[0]==round.order,"nonstatic EndFrame reused or chose order on unqualified raster evidence");
  need(cache->preparationMisses==misses+round.delta,"nonstatic reuse must follow effective order, not raw depth or eligibility alone");
  need(f->scenePixels[r->at(Room::overlap)].owner==0x02000000u,"nonstatic ordering rewrote the selected owner");
 }
 s.requestedLayerView.store(0);
 unsetenv("S9X_REMASTER_STATIC_ROOM");
}

int main() {
#ifdef WALL_ORDER_STARTUP_REGRESSION
 if(std::getenv("WALL_ORDER_STARTUP_NONSTATIC")) {
  S9xRemasterSetLiveFramesEnabled(true);checkSplit(false);return 0;
 }
#endif
 unsetenv("S9X_REMASTER_STATIC_ROOM");
 auto r=std::make_unique<Room>();
 S9xRemasterSetLiveFramesEnabled(true);S9xRemasterSetProfile(r->profile);S9xRemasterInvalidateDungeonContinuity();
 auto &s=S9xRemasterState();size_t builds=0;std::vector<int32_t> physical;
 RemasterLightingFieldCache cpu;
 for(int mode:{0,1,2,3,4,0,5}) {
  if(mode==4)r->c.backgroundScrollX-=48; // source still in view, destination edge just offscreen
  if(mode==0)r->c.backgroundScrollX=Room::x0;
  if(mode==5) {
   // Remove the competing structural usage across the row, then lay an
   // opaque authored-zero floor over the destination in the stock raster.
   // Keep the source strip ROM-proved with its own three intact upstream cells.
   r->put(0,Room::row+9,1);r->put(0,Room::row+10,2);r->put(0,Room::source,3);
   r->attrs[Room::row+9]=1;r->put(0,Room::overlap,7);
  }
  auto f=r->render(mode?0:1,mode==2,mode!=3);
  need(s.staticRoomScene && s.staticRoomScene->valid,"default static path did not run");
  auto &faces=s.staticRoomScene->faces;
  if(!builds)builds=faces.graphBuilds;
  need(faces.graphBuilds==builds+(mode==5),"raster evidence rebuilt the cached room graph (only map edit may rebuild)");
  if(mode==0 && physical.empty())physical.assign(s.runtimeDungeonHeightMap.offsets.begin(),s.runtimeDungeonHeightMap.offsets.end());
  if(mode!=5)need(std::equal(physical.begin(),physical.end(),s.runtimeDungeonHeightMap.offsets.begin()),"ordering changed physical placement map");
  const size_t at=r->at(Room::source);
  const auto p=f->scenePixels.at(at);const auto &i=f->tileInstances.at(p.instanceId-1);
  cpu.update(*f,true);
  const auto inspector=S9xRemasterInspectorEffectiveHeight(&i,nullptr);
  std::cout<<"mode="<<mode<<" base="<<i.heightOffset<<" selected="<<cpu.height[2*at]*255
   <<" claim="<<int(i.visualClaim.status)<<'/'<<i.visualClaim.published<<" comps="<<faces.solved->competitions.size()<<std::endl;
  need(p.owner==0x02000000u && f->mainPixels[at].owner==p.owner && p.tilePixel==0,"stock/scene ownership changed");
  // The occupied base is zero; the three destination bands are 16/8/0.
  // BG1 in front takes the short unanchored branch and cannot borrow BG2's floor.
  const bool publish=mode!=1;
  need(i.visualClaim.published==publish,"static EndFrame must publish the signed winner, or leave the disconnected branch unanchored");
  need(i.heightOffset==(publish?24:0) && cpu.height[2*at+1]==1 &&
   inspector.available && inspector.at(0)==(publish?31:7) && std::abs(cpu.height[2*at]*255-inspector.at(0))<.001f,
   "scene, inspector and CPU did not receive expected signed geometry");
  const auto &stock=f->tileInstances.at(f->mainPixels[at].instanceId-1);
  need(stock.tileId==i.tileId && stock.heightOffset==i.heightOffset && stock.visualClaim==i.visualClaim,"stock inspector differs from scene");
  if(mode!=5)need(faces.solved->cells[0][Room::source].base==24 && faces.solved->ordering.size()==1 &&
   faces.solved->ordering[0]==-1,"frame winner or basis leaked into cached complete room");
  if(mode==1 || mode==5) {
   const auto over=r->at(Room::overlap);
   need(f->scenePixels[over].owner==0x02000000u,"visible overlap ownership was rewritten");
   const auto &front=f->tileInstances.at(f->scenePixels[over].instanceId-1);
   const auto &behind=f->tileInstances.at(f->observedBgPixels[1][over].instanceId-1);
   need(behind.tileId==r->ids[4] && behind.heightOffset==16 && behind.visualClaim.published,
    "losing wall was globally deleted instead of preserving its own floor support");
   if(mode==5)need(front.tileId==r->ids[7] && front.hasPlacementHeight && front.placementHeight[0]==0,
    "front floor lost authored zero or was replaced by the sole wall");
  }
  std::vector<uint8_t> bytes;RemasterFrame replay;
  need(S9xSerializeRemasterFrame(*f,bytes) && S9xDeserializeRemasterFrame(bytes,replay),"overlay frame did not survive packet serialization");
 }
 checkNonstaticEligibility();
 checkSplit(true);
 checkSplit(false);
}
