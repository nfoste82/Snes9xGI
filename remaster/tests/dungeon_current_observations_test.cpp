// Controlled finalized occurrence fixture: these are independently chosen
// expected field values, not the cold room solver or an inferred BG/plane map.
#include "dungeon_current_observations.h"
#include <cassert>
#include <iostream>

int main(int argc,char **argv)
{
	RemasterFrame f;f.width=9;f.height=1;f.area.id=4;
	f.originalRgb555.resize(9);f.sceneRgb555.resize(9);
	auto add=[&](int bg,int base) {
		RemasterFrameTileInstance i;i.source=RemasterSourceType::Background;i.sourceIndex=bg;
		i.tileId={100+f.tileInstances.size(),1,4};i.heightOffset=base;f.tileInstances.push_back(i);
		RemasterFrameAssetMetadata m;m.tileId=i.tileId;m.hasHeight=true;f.assetMetadata.push_back(m);
		return RemasterFramePixel{0x02000000u|unsigned(bg)<<16,uint32_t(f.tileInstances.size()),7};
	};
	auto low=add(0,0),high=add(0,24),peer=add(1,-8),ambiguous=add(0,24),oob=add(0,24),door=add(1,-8),ctx=add(0,24);
	RemasterFrameTileInstance hud;hud.source=RemasterSourceType::Background;hud.sourceIndex=2;
	hud.tileId={222,1,2};hud.material="hud_without_local_metadata";f.tileInstances.push_back(hud);
	const RemasterFramePixel hudPixel{0x02020000,8,0};
	f.profileRomSha256="66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb";
	f.tileInstances[0].hFlip=f.tileInstances[1].hFlip=true;
	f.tileInstances[1].tileId=f.tileInstances[0].tileId; // Exact scene clone of the physical occurrence.
	f.assetMetadata[0].hasNormals=true;f.assetMetadata[0].hasOcclusion=true;f.assetMetadata[0].occlusion.fill(255);
	f.assetMetadata[0].occlusion[7]=0;f.assetMetadata[0].normalXyz[21]=255;f.assetMetadata[0].normalXyz[22]=128;f.assetMetadata[0].normalXyz[23]=128;
	f.assetMetadata[0].normalIgnoreTileTransform=true;
	f.assetMetadata[2].height[7]=3;
	f.tileInstances[3].geometryStatus=RemasterOccurrenceGeometryStatus::Conflict;
	f.assetMetadata[4].tileRole=RemasterTileRole::OutOfBounds;
	f.tileInstances[4].visualClaim={RemasterVisualClaimStatus::Unanchored,128,41,0,false};
	f.tileInstances[5].hasPlacementHeight=true;f.tileInstances[5].placementHeight[7]=12;
	f.assetMetadata[5].hasDoorframeMask=true;f.assetMetadata[5].doorframeMask=128;
	f.contextGeometry[ctx.instanceId].hasHeight=true;f.contextGeometry[ctx.instanceId].height[7]=-5;
	f.mainPixels={low,high,ambiguous,oob,door,ctx,peer,hudPixel,{}};
	f.scenePixels={high,low,ambiguous,oob,door,ctx,peer,{},{}};
	f.subPixels={peer,peer,{},{},{},{},{},{},{}};
	RemasterLightingFieldCache stock,scene;stock.update(f,false);scene.update(f,true);
	const auto near=[](float a,float b){return std::abs(a-b)<0.0001f;};
	assert(stock.height[1] && stock.height[0]==0 && near(255*scene.height[0],24));
	assert(scene.channelSources[0].donors[0].instanceId==high.instanceId &&
		scene.channelSources[0].donors[0].tilePixel==7 && scene.occlusion[0]==0 && scene.surface[1]>0.99);
	assert(!stock.height[2*2+1] && !stock.height[3*2+1] && !scene.height[2*2+1] && !scene.height[3*2+1]);
	assert(near(255*stock.height[4*2],4) && near(255*stock.height[5*2],19) && near(255*stock.height[6*2],-5));
	assert(!stock.height[8*2+1] && stock.channelSources[7].donors[size_t(RemasterMetadataChannel::Material)].instanceId==0);
	if(argc==2){std::ofstream out(argv[1]);assert(out);exportDungeonCurrentObservations(out,f);assert(out.good());}
	std::cout<<"PASS independent stock/scene zero/+24, signed generated/context relief, canonical flip mask, fixed normal, conflict/OOB/absent fields\n";
}
