// No ROM/profile fixtures: a supported opaque floor owns its datum, not the
// unrelated geometry visible on the opposite BG. Missing local data stays absent.
#include "../runtime/lighting_field_cache.h"
#include "../runtime/surface_mesh_cache.h"
#include <cstdlib>
#include <iostream>
static void need(bool b,const char *s){if(!b){std::cerr<<"FAIL "<<s<<'\n';std::exit(1);}}
static RemasterFrame fixture(int bg,int hv,int base){
 RemasterFrame f;f.width=8;f.height=8;f.lightingCoordinateScale=255;f.shiftFieldsValid=true;
 f.profileRomSha256="66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb";
 f.originalRgb555.resize(64,17);f.sceneRgb555=f.originalRgb555;
 for(int j=0;j<2;++j){RemasterFrameTileInstance i;i.tileId={uint64_t(100+j),1,4};i.source=RemasterSourceType::Background;
  i.sourceIndex=j?1-bg:bg;i.hFlip=hv&1;i.vFlip=hv&2;i.heightOffset=j?-21:base;
  i.geometryStatus=RemasterOccurrenceGeometryStatus::Resolved;i.placementTileRole=j?RemasterTileRole::Wall:RemasterTileRole::Floor;i.supportedFloorBase=j?255:base;f.tileInstances.push_back(i);
  RemasterFrameAssetMetadata m;m.tileId=i.tileId;m.tileRole=i.placementTileRole;m.hasHeight=m.hasNormals=j;
  m.height.fill(13);m.hasOcclusion=j;m.occlusion.fill(0);m.hasEmission=j;m.emissionRgba.fill(19);m.hasMaterialSelectors=j;m.materialSelectors.fill("lower");
  for(int p=0;p<64;++p){m.normalXyz[p*3]=255;m.normalXyz[p*3+1]=128;m.normalXyz[p*3+2]=128;}f.assetMetadata.push_back(m);
 }
 for(int p=0;p<64;++p){RemasterFramePixel a{uint32_t(RemasterSourceType::Background)<<24|uint32_t(bg)<<16,1,uint8_t(p)},b{uint32_t(RemasterSourceType::Background)<<24|uint32_t(1-bg)<<16,2,uint8_t(63-p)};
  f.mainPixels.push_back(a);f.scenePixels.push_back(a);f.subPixels.push_back(b);}
 return f;
}
static void parity(RemasterLightingFieldCache &c,const RemasterFrame &f){RemasterLightingFieldCache fresh;fresh.update(f,true,true);
 need(c.height==fresh.height && c.surface==fresh.surface && c.authoredNormals==fresh.authoredNormals && c.semanticNormals==fresh.semanticNormals,"warm/fresh fields");
 RemasterFrameChannelResolver full(f);RemasterFrameHeightResolver compact(f);
 for(size_t p=0;p<64;++p){const auto s=full.select(f,p),h=compact.selectHeight(f,p);need(s.donors[0].instanceId==h.donors[0].instanceId && s.donors[0].instanceId==c.channelSources[p].donors[0].instanceId,"full/compact/cache height selection");need(s.donors[1].instanceId==c.channelSources[p].donors[1].instanceId,"full/cache normal selection");}}
int main(){
 for(int bg=0;bg<2;++bg)for(int hv=0;hv<4;++hv)for(int base:{-32,0,50}){
  auto f=fixture(bg,hv,base);RemasterLightingFieldCache c;c.update(f,true);
  std::cout<<"sample bg="<<bg<<" hv="<<hv<<" base="<<base<<" height="<<c.height[0]*255<<" height_donor="<<c.channelSources[0].donors[0].instanceId<<" normal_donor="<<c.channelSources[0].donors[1].instanceId<<std::endl;
  need(c.channelSources[0].donors[0].instanceId==1,"solved floor datum must win over opposite BG height");
  need(!c.channelSources[0].donors[2].instanceId && c.occlusion[0]==255,"opaque solved sheet must not borrow lower occlusion zero");
  need(c.channelSources[0].donors[3].instanceId==2 && c.emission[0]==19 && c.channelSources[0].donors[4].instanceId==2,"non-geometric emission/material fallback preserved");
  for(int p=0;p<64;++p){need(c.height[p*2]==base/255.f && c.height[p*2+1]==1,"complete own-base sheet including zero");
   need(!c.channelSources[p].donors[1].instanceId,"opposite normal must not cross supported floor");
   need(c.surface[p*4+1]==0 && c.surface[p*4+2]==0 && c.surface[p*4+3]==1 && c.semanticNormals[p],"generated flat up normal");
   need(!c.samples[p].fallbackGround && c.samples[p].known && c.samples[p].sheet,"solved floor is not provisional ground");}
  need(!RemasterFrameChannelResolver(f).effective[0].hasHeight,"generated datum is not painted local coverage");
  parity(c,f);c.update(f,true);need(c.selectedPixels==0,"unchanged cache reuse");
  ++f.tileInstances[0].heightOffset;++f.tileInstances[0].supportedFloorBase;c.update(f,true);parity(c,f);
  // Partial overwrite/true opening selects the lower occurrence only there.
  f.mainPixels[7]=f.scenePixels[7]=f.subPixels[7];c.update(f,true);parity(c,f);need(c.channelSources[7].visible.instanceId==2 && c.height[14]==S9xRemasterSignedHeightField(-21,13),"opening preserves actual lower surface");
  // Explicit channels, including authored zero and context overrides, win.
  f.assetMetadata[0].hasHeight=true;f.assetMetadata[0].height.fill(0);f.assetMetadata[0].hasNormals=true;f.assetMetadata[0].normalXyz.fill(0);f.assetMetadata[0].hasOcclusion=true;f.assetMetadata[0].occlusion.fill(0);c.update(f,true);parity(c,f);
  need(c.channelSources[0].donors[2].instanceId==1 && c.occlusion[0]==0,"explicit preferred occlusion zero preserved");
  need(c.channelSources[0].donors[1].instanceId==1 && !c.semanticNormals[0],"explicit zero normal channel preserved");
  f.contextGeometry[1].hasHeight=true;f.contextGeometry[1].height.fill(9);c.update(f,true);parity(c,f);need(c.height[0]==S9xRemasterSignedHeightField(base+1,9),"context relief preserved");
  for(int negative=0;negative<6;++negative){auto n=fixture(bg,hv,base);
   if(negative==0)n.tileInstances[0].supportedFloorBase=255;
   if(negative==1)n.tileInstances[0].geometryStatus=RemasterOccurrenceGeometryStatus::Unresolved;
   if(negative==2)n.tileInstances[0].geometryStatus=RemasterOccurrenceGeometryStatus::Conflict;
   if(negative==3)n.tileInstances[0].supportedFloorBase=base+1;
   if(negative==4)n.profileRomSha256="other game";
   if(negative==5)n.mainPixels[0].owner=n.scenePixels[0].owner=uint32_t(RemasterSourceType::Background)<<24|uint32_t(1-bg)<<16;
   c.update(n,true);parity(c,n);const unsigned expected=negative==5?0:2;need(c.channelSources[0].donors[0].instanceId==expected && c.channelSources[0].donors[1].instanceId==expected,"unsolved/unclassified/foreign fallback; mismatched owner rejected");}
 }
 std::cout<<"PASS solved floor channels\n";
}
