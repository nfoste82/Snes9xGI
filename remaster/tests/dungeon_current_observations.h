// Diagnostic view of a finalized frame. No room solving, and no gameplay
// plane inference from the raster producer or the lighting donor.
#ifndef REMASTER_DUNGEON_CURRENT_OBSERVATIONS_H
#define REMASTER_DUNGEON_CURRENT_OBSERVATIONS_H
#include "../runtime/lighting_field_cache.h"
#include "../runtime/inspector_height.h"

inline void exportDungeonCurrentObservations(std::ostream &out,const RemasterFrame &f)
{
	const size_t count=size_t(f.width)*f.height;
	std::map<RemasterTileContentId,const RemasterFrameAssetMetadata *> metadata;
	for(const auto &m:f.assetMetadata)metadata[m.tileId]=&m;
	const auto array=[&](const auto &v){out<<'[';bool first=true;for(const auto x:v){if(!first)out<<',';first=false;out<<+x;}out<<']';};
	const auto ref=[&](const RemasterFramePixel &p){out<<'['<<p.instanceId<<','<<unsigned(p.tilePixel)<<','<<p.owner<<']';};
	auto precision=out.precision();out<<std::setprecision(std::numeric_limits<float>::max_digits10);
	out<<"{\"format\":\"finalized-dungeon-observation-v1\",\"width\":"<<f.width<<",\"height\":"<<f.height
		<<",\"alttp\":"<<(f.profileRomSha256=="66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb")
		<<",\"out_of_bounds_role\":"<<unsigned(RemasterTileRole::OutOfBounds)
		<<",\"lighting_coordinate_scale\":"<<f.lightingCoordinateScale<<",\"instances\":[";
	for(size_t i=0;i<f.tileInstances.size();++i) {
		if(i)out<<',';
		const auto &a=f.tileInstances[i];const auto m=metadata.find(a.tileId);
		const auto &source=m==metadata.end()?RemasterFrameAssetMetadata{}:*m->second;
		const auto g=S9xRemasterResolveFrameGeometry(source,f,i);
		// A material string alone is not a lighting donor when the field has no
		// metadata pointer (an unadorned stock HUD tile can have such a string).
		const bool hasFieldMetadata=m!=metadata.end() || a.geometryStatus!=RemasterOccurrenceGeometryStatus::Inherit ||
			a.hasPlacementHeight || a.hasPlacementNormals || a.hasPlacementOcclusion || f.contextGeometry.count(i+1);
		const unsigned presence=hasFieldMetadata ? (unsigned(g.hasHeight) | (unsigned(g.hasNormals)<<1) | (unsigned(g.hasOcclusion)<<2) |
			(unsigned(g.hasEmission)<<3) | (unsigned(g.hasMaterialSelectors || !a.material.empty())<<4) |
			(unsigned(g.hasDoorframeMask)<<5) | (unsigned(g.tileRole!=RemasterTileRole::Unknown)<<6)) : 0;
		const auto overlay=S9xRemasterInspectorEffectiveHeight(&a,g.hasHeight?&g.height:nullptr);
		const char *heightSource="missing",*normalSource="missing";
		const auto sources=[&](bool height)->const char *{
			if(!(height?g.hasHeight:g.hasNormals))return "missing";
			if(f.contextGeometry.count(i+1))return "context";
			if(height?a.hasPlacementHeight:a.hasPlacementNormals)return "placement";
			if(source.geometryByFlip) {
				const auto &v=source.flipGeometry[S9xRemasterGeometryFlipIndex(a.hFlip,a.vFlip)];
				if(height?v.hasHeight:v.hasNormals)return "flip";
			} else if(source.geometryByFacing && a.geometryFacing>=1 && a.geometryFacing<=4) {
				const auto &v=source.facingGeometry[a.geometryFacing-1];
				if(height?v.hasHeight:v.hasNormals)return "facing";
			}
			return "default";
		};
		heightSource=sources(true);normalSource=sources(false);
		out<<"{\"source\":"<<unsigned(a.source)<<",\"index\":"<<unsigned(a.sourceIndex)
			<<",\"hash\":\""<<std::hex<<a.tileId.hash<<std::dec<<"\",\"tile_id\":["<<unsigned(a.tileId.hashVersion)<<','<<unsigned(a.tileId.bitDepth)
			<<"],\"channel_presence\":"<<presence<<",\"word_inputs\":["<<a.tileNumber<<','<<a.vramAddress<<','
			<<unsigned(a.palette)<<','<<unsigned(a.ppuPriority)<<','<<a.hFlip<<','<<a.vFlip<<"],\"facing\":"<<unsigned(a.geometryFacing)
			<<",\"occurrence_status\":"<<unsigned(a.geometryStatus)<<",\"offset\":"<<a.heightOffset<<",\"floor_support\":"<<a.supportedFloorBase
			<<",\"role\":"<<unsigned(g.tileRole)<<",\"claim\":["<<unsigned(a.visualClaim.status)<<','<<a.visualClaim.cell<<','
			<<a.visualClaim.component<<','<<a.visualClaim.published<<",\""<<std::hex<<a.visualClaim.mask<<std::dec<<"\"],\"local_height_source\":\""
			<<heightSource<<"\",\"local_normal_source\":\""<<normalSource<<"\",\"normal_ignore_tile_transform\":"<<a.placementNormalIgnoreTileTransform
			<<",\"effective_normal_ignore_tile_transform\":"<<g.normalIgnoreTileTransform<<",\"normal_yaw\":"<<int(a.normalYaw)
			<<",\"doorframe_mask\":";
		if(g.hasDoorframeMask)out<<'"'<<std::hex<<g.doorframeMask<<std::dec<<'"';else out<<"null";
		out<<",\"local_height\":";if(g.hasHeight)array(g.height);else out<<"null";
		out<<",\"local_normal\":";if(g.hasNormals)array(g.normalXyz);else out<<"null";
		out<<",\"local_occlusion\":";if(g.hasOcclusion)array(g.occlusion);else out<<"null";
		out<<",\"terrain_height\":";
		if(a.terrainOffset.hasHeight)array(a.terrainOffset.height);else out<<"null";
		out<<",\"bound_location\":";
		const auto at=f.contextLocations.find(i+1);
		if(at==f.contextLocations.end())out<<"null";
		else {const auto &c=at->second;out<<'['<<c.area<<','<<unsigned(c.background)<<','<<c.x<<','<<c.y<<']';}
		out<<",\"inspector_effective\":";
		if(overlay.available && !S9xRemasterInstanceGeometryUnresolved(a)){out<<'[';for(unsigned p=0;p<64;p++){if(p)out<<',';out<<overlay.at(p);}out<<']';}else out<<"null";
		out<<'}';
	}
	out<<"],\"rasters\":{";bool next=false;
	auto raster=[&](const char *name,const std::vector<RemasterFramePixel> &pixels){
		if(next)out<<',';next=true;out<<'"'<<name<<"\":";
		if(pixels.size()!=count || !count){out<<"null";return;}
		out<<'[';for(size_t p=0;p<count;p++){if(p)out<<',';ref(pixels[p]);}out<<']';
	};
	raster("stock_main",f.mainPixels);raster("stock_sub",f.subPixels);raster("scene",f.scenePixels);
	const char *names[]={"main_bg1","main_bg2","sub_bg1","sub_bg2"};
	for(unsigned bg=0;bg<4;bg++)raster(names[bg],f.observedBgPixels[bg]);
	out<<"},\"observed_bg_depth\":[";
	for(unsigned bg=0;bg<4;bg++){if(bg)out<<',';const auto &depth=f.observedBgDepth[bg];if(depth.size()==count)array(depth);else out<<"null";}
	out<<"],\"channels\":[\"height\",\"normals\",\"occlusion\",\"emission\",\"material\",\"doorframe\",\"role\"],\"fields\":{";
	auto fields=[&](const char *name,bool scene){
		out<<'"'<<name<<"\":";
		if(!count || f.mainPixels.size()!=count || (scene && f.scenePixels.size()!=count)){out<<"null";return;}
		RemasterLightingFieldCache cache;cache.update(f,scene,true);
		out<<'[';
		for(size_t i=0;i<count;i++) {
			if(i)out<<',';
			const auto &s=cache.samples[i];const auto &channels=cache.channelSources[i];
			out<<'[';ref(channels.visible);out<<",[";
			for(size_t k=0;k<channels.donors.size();++k){if(k)out<<',';ref(channels.donors[k]);}
			out<<"],";
			if(cache.height[2*i+1])out<<cache.height[2*i]*255.f;else out<<"null";
			out<<','<<s.known<<','<<s.fallbackGround<<','<<unsigned(cache.occlusion[2*i])<<','<<unsigned(cache.occlusion[2*i+1])
				<<','<<cache.surface[4*i+1]<<','<<cache.surface[4*i+2]<<','<<cache.surface[4*i+3]
				<<','<<bool(cache.authoredNormals[i])<<','<<bool(cache.semanticNormals[i])<<','<<bool(cache.opposite[i])<<']';
		}
		out<<']';
	};
	fields("stock",false);out<<',';fields("scene",true);
	out<<"}}";out.precision(precision);
}
#endif
