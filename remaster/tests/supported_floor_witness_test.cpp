#include "../runtime/remaster.h"
#include "../runtime/lighting_field_cache.h"
#include <cstdlib>
#include <iostream>
#include <cstdio>
static void need(bool b,const char*s){if(!b){std::cerr<<"FAIL "<<s<<'\n';std::exit(1);}}
static RemasterFrame frame(){
 RemasterFrame f;f.width=8;f.height=8;f.shiftFieldsValid=true;f.originalRgb555.resize(64);f.sceneRgb555.resize(64);
 f.profileRomSha256="66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb";
 for(int j=0;j<2;++j){RemasterFrameTileInstance i;i.source=RemasterSourceType::Background;i.sourceIndex=j;i.tileId={uint64_t(200+j),1,4};f.tileInstances.push_back(i);
  RemasterFrameAssetMetadata m;m.tileId=i.tileId;m.tileRole=j?RemasterTileRole::Wall:RemasterTileRole::Floor;m.hasHeight=m.hasNormals=j;m.height.fill(19);m.normalXyz.fill(180);f.assetMetadata.push_back(m);}
 for(int p=0;p<64;++p){f.mainPixels.push_back({uint32_t(RemasterSourceType::Background)<<24,1,uint8_t(p)});f.subPixels.push_back({uint32_t(RemasterSourceType::Background)<<24|1<<16,2,uint8_t(p)});}
 return f;
}
static RemasterFrame publish(const RemasterFrame &f){
 RemasterStaticRoomScene s;s.geometry=f;s.geometry.width=512;s.geometry.height=1024;s.geometry.scenePixels.assign(512*1024,{});s.local.resize(2);s.local[0].role=RemasterTileRole::Floor;
 for(int y=0;y<8;++y)for(int x=0;x<8;++x)s.geometry.scenePixels[y*512+x]=f.mainPixels[y*8+x];
 auto out=f;out.scenePixels=out.mainPixels;RemasterDungeonFloorContext c;s.publish(out,c);return out;
}
int main(){
 auto f=frame();auto unsupported=publish(f);RemasterLightingFieldCache fields;fields.update(unsupported,true);
 need(fields.channelSources[0].donors[0].instanceId==2,"static unsupported no-local Floor at default zero cannot own geometry");
 auto m=std::make_unique<RemasterDungeonHeightMap>();m->roomIndex=7;m->hasRoomGeometry=true;m->hasPlaneOffsets=true;m->offsets.fill(255);for(auto &p:m->planeOffsets)p.fill(255);
 RemasterDungeonFloorContext c;c.verifiedAlttpRom=c.indoors=true;c.roomIndex=7;
 auto d=std::make_shared<RemasterRoomDiagnostics>();m->roomDiagnostics=d;m->producerHashes[0]=200;
 for(int base:{0,50,-24})for(int bad=0;bad<7;++bad){auto a=f;m->offsets[0]=base;m->planeOffsets[0][0]=base;m->planeOffsets[1][0]=255;m->producerHashes[0]=200;m->producerFlips[0]=0;
  auto &v=d->cells[0];v={};v.floorId=0;v.floorBase=base;v.planeObserved=true;
  if(bad==1)m->offsets[0]=255;
  if(bad==2)m->producerHashes[0]=999;
  if(bad==3)m->producerFlips[0]=1;
  if(bad==4)v.floorId=-1;
  if(bad==5)v.heightConflict=true;
  if(bad==6){m->planeOffsets[0][0]=base+1;m->planeOffsets[1][0]=base+2;d->cells[4096]=v;d->cells[4096].floorBase=base+2;}else d->cells[4096]={};
  S9xRemasterApplyDungeonHeightMap(a,c,*m,nullptr,nullptr,0);a.scenePixels=a.mainPixels;
  if(!bad){auto opposite=std::make_unique<RemasterDungeonHeightMap>();opposite->roomIndex=7;opposite->offsets.fill(255);
   S9xRemasterApplyDungeonHeightMap(a,c,*opposite,nullptr,nullptr,1);
   need(a.tileInstances[0].supportedFloorBase==base,"opposite BG application preserves support witness");}
  for(bool useStatic:{false,true}){auto out=useStatic?publish(a):a;fields.update(out,true,true);
   need((fields.channelSources[0].donors[0].instanceId!=2)==(bad==0),"map support witness rejects unknown/conflicting/overwritten ownership on both paths");
   if(!bad){need(fields.height[0]==base/255.f && fields.semanticNormals[0],"map supported signed/zero base and generated normal");
    need(fields.samples[0].sheet && !fields.samples[0].solidWall && !fields.samples[0].fallbackGround && fields.samples[0].domain==RemasterSurfaceMesh::FloorDomain,"both static and Inherit map support classify physical Floor sheet");
    need(!RemasterFrameChannelResolver(out).effective[fields.channelSources[0].visible.instanceId-1].hasHeight,"support is not local authored coverage");
    std::vector<uint8_t> bytes;need(S9xSerializeRemasterFrame(out,bytes),"capture serialize");RemasterFrame replay;need(S9xDeserializeRemasterFrame(bytes,replay),"capture deserialize");fields.update(replay,true,true);need(fields.height[0]==base/255.f && fields.channelSources[0].donors[0].instanceId!=2,"capture preserves actual support witness");
    auto noWitness=out;for(auto &i:noWitness.tileInstances)i.supportedFloorBase=255;
    fields.update(noWitness,true);need(fields.channelSources[0].donors[0].instanceId==2,"warm witness revocation invalidates cache");fields.update(out,true);need(fields.height[0]==base/255.f && fields.samples[0].sheet,"warm support switchback");
    auto invalid=out;invalid.tileInstances[out.mainPixels[0].instanceId-1].supportedFloorBase=base+1;need(!S9xSerializeRemasterFrame(invalid,bytes),"write rejects stale witness");
    invalid=out;invalid.schemaVersion=46;need(!S9xSerializeRemasterFrame(invalid,bytes),"old wire must not silently discard support");
    noWitness.schemaVersion=46;need(S9xSerializeRemasterFrame(noWitness,bytes) && S9xDeserializeRemasterFrame(bytes,replay),"preserve legacy packet input");fields.update(replay,true,true);need(fields.channelSources[0].donors[0].instanceId==2,"legacy generic Resolved Floor cannot attest map support");}
  }
 }
 std::cout<<"PASS supported floor witness production map/static/replay\n";
}
