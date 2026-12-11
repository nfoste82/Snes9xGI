// Read only two production replay packets; compare effective samples, not clone IDs.
#include "../runtime/lighting_field_cache.h"
#include <iostream>
#include <stdexcept>
static void check(bool ok,const char *message) {if(!ok)throw std::runtime_error(message);}
int main(int argc,char **argv) {try {
 check(argc==4,"usage: baseline.s9xrmf candidate.s9xrmf expected-offset");
 RemasterFrame a,b;check(S9xReadRemasterFrame(argv[1],a) && S9xReadRemasterFrame(argv[2],b),"packet read");
 const int base=std::stoi(argv[3]);
 check(a.width==b.width && a.height==b.height && a.originalRgb555==b.originalRgb555 && a.sceneRgb555==b.sceneRgb555,"RGB or dimensions changed");
 check(a.observedBgDepth==b.observedBgDepth,"observed depth changed");
 const RemasterFrameChannelResolver ar(a),br(b);
 RemasterLightingFieldCache ac,bc;ac.update(a,true);bc.update(b,true);
 size_t oldUnknown=0,selected=0,nonOob=0;
 for(size_t p=0;p<b.mainPixels.size();p++) {
  const auto bp=bc.channelSources[p].visible;
  const bool oob=bp.instanceId && br.effective[bp.instanceId-1].tileRole==RemasterTileRole::OutOfBounds;
  if(oob) {
   const auto &bi=b.tileInstances[bp.instanceId-1];const auto &m=br.effective[bp.instanceId-1];
   check(bi.visualClaim.published && bi.heightOffset==base && bc.height[p*2+1]==1 &&
    bc.height[p*2]==S9xRemasterSignedHeightField(base,m.height[bp.tilePixel]),"selected OOB offset or CPU height");
   ++selected;oldUnknown+=!ac.height[p*2+1];
  } else {
   check(ac.height[p*2]==bc.height[p*2] && ac.height[p*2+1]==bc.height[p*2+1],"non-OOB height changed");
   check(std::equal(ac.surface.begin()+p*4,ac.surface.begin()+p*4+4,bc.surface.begin()+p*4),"non-OOB surface changed");
   ++nonOob;
  }
 }
 auto raster=[&](const std::vector<RemasterFramePixel> &av,const std::vector<RemasterFramePixel> &bv) {
  check(av.size()==bv.size(),"raster denominator changed");size_t published=0;
  for(size_t p=0;p<bv.size();p++) {
   const auto ap=av[p],bp=bv[p];check(ap.owner==bp.owner && ap.tilePixel==bp.tilePixel && bool(ap.instanceId)==bool(bp.instanceId),"raster owner changed");
   if(!bp.instanceId)continue;
   const auto &i=a.tileInstances[ap.instanceId-1],&j=b.tileInstances[bp.instanceId-1];
   check(i.tileId==j.tileId && i.source==j.source && i.sourceIndex==j.sourceIndex && i.tileNumber==j.tileNumber &&
    i.palette==j.palette && i.hFlip==j.hFlip && i.vFlip==j.vFlip,"occurrence identity changed");
   const auto &m=ar.effective[ap.instanceId-1],&n=br.effective[bp.instanceId-1];
   if(n.tileRole==RemasterTileRole::OutOfBounds && j.visualClaim.published) {
    check(j.heightOffset==base && (!m.hasHeight || (n.hasHeight && m.height==n.height)),"published raster OOB height/relief");
    const auto v=bc.channelSources[p].visible;
    check(v.instanceId && v.owner==bp.owner && v.tilePixel==bp.tilePixel &&
     b.tileInstances[v.instanceId-1].tileId==j.tileId,"hidden ownership promoted");
    ++published;
   } else if(n.tileRole!=RemasterTileRole::OutOfBounds) {
    check(i.heightOffset==j.heightOffset && i.supportedFloorBase==j.supportedFloorBase && i.visualClaim==j.visualClaim &&
     m.tileRole==n.tileRole && m.hasHeight==n.hasHeight && m.height==n.height,"non-OOB occurrence geometry changed");
   }
   if(m.hasNormals || n.tileRole!=RemasterTileRole::OutOfBounds)
    check(m.hasNormals==n.hasNormals && m.normalXyz==n.normalXyz && m.normalIgnoreTileTransform==n.normalIgnoreTileTransform,"authored/effective normals changed");
   check(m.hasOcclusion==n.hasOcclusion && m.occlusion==n.occlusion,"occlusion changed");
  }
  std::cout<<' '<<published;
 };
 std::cout<<"published main/sub/scene/observed:";raster(a.mainPixels,b.mainPixels);raster(a.subPixels,b.subPixels);raster(a.scenePixels,b.scenePixels);
 for(int i=0;i<4;i++)raster(a.observedBgPixels[i],b.observedBgPixels[i]);
 check(selected && nonOob,"missing comparison denominator");
 std::cout<<"\nselected="<<selected<<" baseline_unknown="<<oldUnknown<<" unchanged_non_oob="<<nonOob<<"\n";
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
