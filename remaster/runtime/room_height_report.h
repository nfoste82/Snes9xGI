#ifndef S9X_REMASTER_ROOM_HEIGHT_REPORT_H
#define S9X_REMASTER_ROOM_HEIGHT_REPORT_H

#include "lighting_field_cache.h"
#include "dungeon_room_structure.h"

// Called once on the producer with current, complete WRAM/VRAM evidence.
// The output owns everything the browser needs; it does not borrow game RAM.
inline std::string S9xRemasterRoomHeightReport(const RemasterRoomHeightTrace::Trace &trace,
	const RemasterDungeonFloorContext &c,const RemasterProfile &profile,
	const RemasterDungeonFloorContext::Placement *bg1,const RemasterDungeonFloorContext::Placement *bg2,
	const RemasterDungeonHeightMap &map1,const RemasterDungeonHeightMap &map2,
	const RemasterStaticRoomScene *scene,uint32_t frame,bool reviewMapActive,
	const std::map<RemasterTileContentId,RemasterTileRole> &annotationRoles,
	const RemasterFrame *capturedViewport,const std::array<int,4> *scrollX,const std::array<int,4> *scrollY,
	const std::array<int,4> *roomComposition,const S9xRemasterVisibleFace::RoomBoundaryDatum &boundary,
	const RemasterDungeonRoomStructure *structure=nullptr)
{
	using Surface=RemasterDungeonFloorContext::Surface;
	const RemasterDungeonFloorContext::Placement *tiles[]={bg1,bg2};
	const RemasterDungeonHeightMap *maps[]={&map1,&map2};
	std::ostringstream out;
	out<<"{\"version\":3,\"room\":"<<trace.room<<",\"frame\":"<<frame
		<<",\"link\":["<<(c.linkX&511)<<','<<(c.linkY&511)<<','<<int(c.linkPlane)<<']'
		<<",\"camera\":["<<(c.backgroundScrollX&511)<<','<<(c.backgroundScrollY&511)<<']'
		<<",\"fallbackRise\":"<<int(profile.upperFloorHeight)
		<<",\"wallScope\":"<<(trace.wallsRan?(trace.completeRoomProjection?2:1):0)
		<<",\"reviewMapActive\":"<<reviewMapActive<<",\"truncated\":"<<trace.truncated;
	out<<",\"physicalHistory\":\""<<(structure?"retained":"traced")<<'"';
	if(structure)out<<",\"datumScope\":\"initial completed-room immutable BG and gameplay planes\"";
	out<<",\"doorSeeds\":";
	S9xRemasterWriteDungeonDoorSeeds(out,map2.reachability?&map2.reachability->doorSeeds:nullptr);
	out<<",\"unresolvedDoorRoomDatumsByBg\":[";S9xRemasterWriteDoorRelativeDatums(out,map1);
	out<<',';S9xRemasterWriteDoorRelativeDatums(out,map2);out<<']';
	out<<",\"outOfBoundsDatum\":{\"status\":\""<<S9xRemasterVisualClaimName(boundary.status)
		<<"\",\"placements\":"<<boundary.sheets<<",\"eligibleWalls\":"<<boundary.walls<<",\"offset\":";
	if(boundary.status==RemasterVisualClaimStatus::Solved)out<<boundary.base;else out<<"null";
	out<<",\"wall\":";
	if(boundary.wall<0)out<<"null";
	else out<<"{\"bg\":"<<boundary.wall/4096<<",\"cell\":"<<boundary.wall%4096<<",\"plane\":"<<boundary.plane<<",\"offset\":"<<boundary.wallBase<<'}';
	out<<"},\"palette\":";
	if(!c.emitterPalette)out<<"null";
	else {
		out<<'[';
		for(int i=0;i<128;i++) { if(i)out<<',';out<<c.emitterPalette[i]; }
		out<<']';
	}
	if(const auto &reach=structure?c.reachability:map2.reachability) {
		out<<",\"reachability\":{\"scope\":\"Cardinal support model on current collision: Link and "<<reach->doors
			<<" independent door interior starts, "<<reach->usedStairArcs<<'/'<<reach->stairArcs<<" directed stair transitions used. "
			<<(reach->qualified?"Other special movement is not modeled.":"Some room transitions are unmodeled; existing support votes may be retained.")
			<<"\",\"bodyCells\":[";
		for(int p=0;p<2;p++) {
			if(p)out<<',';
			out<<'[';bool first=true;
			for(int i=0;i<4096;i++)if(reach->body[p][i]) { if(!first)out<<',';first=false;out<<i; }
			out<<']';
		}
		out<<"],\""<<(structure?"initialSupportOutsideLiveBody":"connectedFloors")<<"\":[";
		bool first=true;
		for(int bg=0;bg<2;bg++)if(const auto &owners=maps[bg]->wallFloorOwners) {
			for(int i=0;i<4096;i++)for(int p=0;p<2;p++)if(!reach->body[p][i] && (*owners)[p][i]>=0 &&
				(reach->qualified || maps[bg]->occupiedFloorOwners[p][i]<0)) {
				if(!first)out<<',';first=false;out<<'['<<(bg*4096+i)<<','<<p<<']';
			}
		}
		if(map1.placedFloorSupport)for(int i=0;i<4096;i++) {
			const auto &v=(*map1.placedFloorSupport)[i];
			if(v.adjacentWitness<0 || reach->body[v.plane][i] || map1.wallFloorOwner(v.plane,i)>=0)continue;
			if(!first)out<<',';first=false;out<<'['<<i<<','<<int(v.plane)<<']';
		}
		out<<"]}";
	}
	out<<",\"events\":";trace.writeEvents(out);
	out<<",\"tiles\":[";
	const auto writeArray=[&](const auto &values,bool available) {
		if(!available){out<<"null";return;}
		out<<'[';bool first=true;
		for(auto v:values){if(!first)out<<',';first=false;out<<int(v);}out<<']';
	};
	for(int bg=0;bg<2;bg++)for(int cell=0;cell<4096;cell++) {
		const int pos=bg*4096+cell;
		if(pos)out<<',';
		const auto &t=tiles[bg][cell];const auto &map=*maps[bg];
		const int at=(bg?0:8192)+2*cell,word=c.constructedMaps[at]|c.constructedMaps[at+1]<<8;
		const int graphicsBase=bg || c.bg1GraphicsBase==0xffff?c.graphicsBase:c.bg1GraphicsBase;
		const uint16_t address=uint16_t(graphicsBase+(word&1023)*32);
		std::array<uint8_t,64> ink{};int opaque=0;
		for(int y=0;y<8;y++)for(int x=0;x<8;x++) {
			auto &pixel=ink[y*8+x];
			for(int p=0;p<4;p++)pixel|=((c.graphics[uint16_t(address+(p/2)*16+y*2+p%2)]>>(7-x))&1)<<p;
			opaque+=pixel!=0;
		}
		const RemasterTileContentId id{t.tileHash,1,4};
		const auto found=profile.assets.find(id);
		const auto *asset=found==profile.assets.end()?nullptr:&found->second;
		const auto profileRole=asset?asset->tileRole:RemasterTileRole::Unknown;
		auto metadataRole=profileRole;
		const auto annotation=annotationRoles.find(id);
		const bool fromSidecar=(!asset || !asset->hasTileSemantics) && annotation!=annotationRoles.end();
		if(fromSidecar)metadataRole=annotation->second;
		const auto contexts=profile.tileContexts.find(id);
		const RemasterContextLocation location{c.roomIndex,uint16_t(cell%64),uint16_t(cell/64),uint8_t(bg)};
		const auto *context=contexts==profile.tileContexts.end()?nullptr:S9xRemasterTileContextAt(profile,id,contexts->second,&location);
		const auto *flip=asset && asset->geometryByFlip?&asset->flipGeometry[S9xRemasterGeometryFlipIndex(t.hflip,t.vflip)]:nullptr;
		const RemasterGeometryLayers *authoredHeight=context?static_cast<const RemasterGeometryLayers*>(context):flip && flip->hasHeight?flip:asset;
		const RemasterGeometryLayers *authoredNormal=context?static_cast<const RemasterGeometryLayers*>(context):flip && flip->hasNormals?flip:asset;
		const bool hasAuthoredHeight=authoredHeight && authoredHeight->hasHeight;
		const bool hasAuthoredNormal=authoredNormal && authoredNormal->hasNormals;
		const bool ignoreFlip=context?context->normalIgnoreTileTransform:(flip && flip->hasNormals) || (asset && asset->normalIgnoreTileTransform);
		const RemasterRoomDiagnostic empty;
		const auto &d0=map.roomDiagnostics?map.roomDiagnostics->cells[cell]:empty;
		const auto &d1=map.roomDiagnostics?map.roomDiagnostics->cells[4096+cell]:empty;
		const auto &visual=trace.visual[pos];
		const bool wall=t.surface==Surface::Wall || d0.wall || d1.wall || metadataRole==RemasterTileRole::Wall || metadataRole==RemasterTileRole::WallCorner;
		const bool floor=t.surface==Surface::Floor || t.diagnosticAuthoredFloor || t.diagnosticRomFloorTrim || metadataRole==RemasterTileRole::Floor;
		const int offset=map.roomIndex==c.roomIndex?map.offsets[cell]:255;
		int issues=0;
		if(wall && offset==255 && !trace.publicationSeen[1][pos])issues|=2;
		if((wall || floor) && !hasAuthoredHeight)issues|=4;
		if((wall || floor) && !hasAuthoredNormal)issues|=8;
		if(d0.heightConflict || d1.heightConflict || visual.status==int(RemasterVisualClaimStatus::Conflict))issues|=16;
		if(opaque && metadataRole==RemasterTileRole::Unknown)issues|=32;
		if(t.stairSourceAmbiguous)issues|=64;
		const auto writeBase=[&](int base,int unknown) { if(base==unknown)out<<"null";else out<<base; };
		out<<'['<<word<<",\""<<std::hex<<std::setw(16)<<std::setfill('0')<<t.tileHash<<std::dec<<"\","
			<<int(t.surface)<<','<<int(profileRole)<<','<<opaque<<','<<issues<<',';
		writeBase(offset,255);out<<',';
		writeBase(map.hasPlaneOffsets?map.planeOffsets[0][cell]:255,255);out<<',';
		writeBase(map.hasPlaneOffsets?map.planeOffsets[1][cell]:255,255);
		out<<','<<visual.status<<',';writeBase(visual.base,INT_MIN);
		out<<','<<visual.component<<','<<trace.publicationSeen[1][pos]<<','<<t.wallTemplateOffset
			<<','<<int(c.collisionAttributes[cell])<<','<<int(c.collisionAttributes[cell+4096])
			<<','<<d0.floorId<<','<<d1.floorId<<','<<int(d0.uphillDirections|d1.uphillDirections)
			<<','<<(context?2:flip?1:0)<<','<<ignoreFlip<<',';
		writeArray(t.height,t.hasHeight);out<<',';
		if(hasAuthoredNormal)writeArray(authoredNormal->normalXyz,true);else out<<"null";
		out<<",\"";static constexpr char hex[]="0123456789abcdef";
		for(auto index:ink)out<<hex[index];
		out<<"\","; // sample the actual full-room published field, including split masks
		if(!scene)out<<"null,null";
		else {
			std::array<int,64> heights;heights.fill(INT_MIN);
			std::array<int,192> normals;normals.fill(-1);
			const auto &f=scene->geometry;
			for(int y=0;y<8;y++)for(int x=0;x<8;x++) {
				const auto &px=f.scenePixels[(bg*512+cell/64*8+y)*512+cell%64*8+x];
				if(!px.instanceId || px.tilePixel>=64 || !ink[px.tilePixel])continue;
				const auto &i=f.tileInstances[px.instanceId-1];const auto &local=scene->local[px.instanceId-1];
				if(local.hasHeight && (local.role!=RemasterTileRole::OutOfBounds || i.hasAuthoredRoomBase || i.visualClaim.published))heights[y*8+x]=i.heightOffset+local.height[px.tilePixel];
				else if(i.supportedFloorBase!=255)heights[y*8+x]=i.supportedFloorBase;
				if(local.hasNormals) {
					const auto *n=local.normals.data()+px.tilePixel*3;
					float nx=n[0]/127.5f-1,ny=n[1]/127.5f-1,nz=n[2]/127.5f-1;
					S9xRemasterTransformNormalForTileInstance(i,nx,ny,nz,local.ignoreTransform);
					const auto encode=[](float v) { return int(std::lround(std::max(-1.0f,std::min(1.0f,v))*127.5f+127.5f)); };
					normals[(y*8+x)*3]=encode(nx);normals[(y*8+x)*3+1]=encode(ny);normals[(y*8+x)*3+2]=encode(nz);
				}
			}
			const auto writeSamples=[&](const auto &samples,int missing) {
				if(std::all_of(samples.begin(),samples.end(),[&](int v){return v==missing;})){out<<"null";return;}
				out<<'[';bool first=true;for(int v:samples){if(!first)out<<',';first=false;writeBase(v,missing);}out<<']';
			};
			writeSamples(heights,INT_MIN);out<<',';writeSamples(normals,-1);
		}
		out<<','<<hasAuthoredHeight<<','<<int(map.fallbackDirections[cell])<<','<<int(metadataRole)<<','<<fromSidecar<<',';
		if(map.placedFloorSupport && (*map.placedFloorSupport)[cell].plane<2)out<<int((*map.placedFloorSupport)[cell].plane);
		else out<<"null";
		out<<']';
	}
	out<<']';
	if(map1.authoredRoomOffsets || map2.authoredRoomOffsets) {
		out<<",\"authoredRoomBases\":[";bool first=true;
		for(int bg=0;bg<2;++bg)for(int i=0;i<4096;++i)if(maps[bg]->hasAuthoredRoomOffset(i)) {
			if(!first)out<<',';first=false;
			out<<'['<<bg<<','<<i%64<<','<<i/64<<','<<maps[bg]->offsets[i]<<']';
		}
		out<<']';
	}
	if(structure) {
		// Additive BG/cell inventory; the legacy tiles are live publication.
		// Each tuple is status, signed base or null, initial support owner.
		out<<",\"initialStructuralDatums\":[";bool first=true;
		for(const auto &bg:structure->cells)for(const auto &cell:bg) {
			if(!first)out<<',';first=false;out<<'[';bool inner=true;
			for(const auto *channel:{&cell.floor,&cell.surface})for(const auto &datum:*channel) {
				if(!inner)out<<',';inner=false;out<<'['<<unsigned(datum.status)<<',';
				if(datum.status==RemasterDungeonRoomStructure::Status::Solved)out<<datum.base;else out<<"null";
				out<<','<<datum.owner<<']';
			}
			out<<']';
		}
		out<<']';
	}
	if(roomComposition) {
		out<<",\"roomComposition\":["<<(*roomComposition)[0]<<','<<(*roomComposition)[1]
			<<','<<(*roomComposition)[2]<<','<<(*roomComposition)[3]<<']';
	}
	if(capturedViewport && capturedViewport->width && capturedViewport->height &&
		capturedViewport->originalRgb555.size()==size_t(capturedViewport->width)*capturedViewport->height &&
		capturedViewport->mainPixels.size()==capturedViewport->originalRgb555.size()) {
		const auto &viewport=*capturedViewport;
		const size_t pixelCount=size_t(viewport.width)*viewport.height;
		out<<",\"viewport\":{\"width\":"<<viewport.width<<",\"height\":"<<viewport.height<<",\"rgb\":[";
		for(size_t at=0;at<pixelCount;at++){if(at)out<<',';out<<viewport.originalRgb555[at];}
		out<<"],\"owner\":[";
		for(size_t at=0;at<pixelCount;at++) {
			if(at)out<<',';
			int owner=-1;
			const auto &px=viewport.mainPixels[at];
			if(scrollX && scrollY && px.instanceId && px.instanceId<=viewport.tileInstances.size() && px.tilePixel<64) {
				const auto &i=viewport.tileInstances[px.instanceId-1];const int bg=i.sourceIndex;
				if(i.source==RemasterSourceType::Background && bg<2) {
					const int x=(int(at%viewport.width)+(*scrollX)[bg])&511,y=(int(at/viewport.width)+(*scrollY)[bg])&511;
					const int cell=(y/8)*64+x/8,addr=(bg?0:8192)+cell*2;
					const int word=c.constructedMaps[addr]|c.constructedMaps[addr+1]<<8;
					if(i.tileId.hash==tiles[bg][cell].tileHash && i.tileNumber==(word&1023) && i.palette==((word>>10)&7) &&
						i.hFlip==bool(word&0x4000) && i.vFlip==bool(word&0x8000) &&
						px.tilePixel==(i.vFlip?7-y%8:y%8)*8+(i.hFlip?7-x%8:x%8)) owner=(bg*512+y)*512+x;
				}
			}
			out<<owner;
		}
		// The complete-room plates do not include the per-frame wall choice.
		// Sample the same selected field used by lighting for the stock viewport.
		RemasterLightingFieldCache field;
		field.update(viewport,!viewport.scenePixels.empty(),true);
		out<<"],\"heightField\":[";
		for(size_t at=0;at<pixelCount;at++) {
			if(at)out<<',';
			if(field.height[at*2+1]>.5f)out<<field.height[at*2]*255;
			else out<<"null";
		}
		out<<"]}";
	}
	out<<'}';return out.str();
}

#endif
