#ifndef S9X_STATIC_ROOM_PROTOTYPE_H
#define S9X_STATIC_ROOM_PROTOTYPE_H
// Isolated, synchronous prototype: one scene for both 512x512 BG planes.
// Dynamic actor/sprite processing and emission remain outside this cache.
struct RemasterStaticRoomScene {
	uint16_t room=0xffff;
	uint64_t profile=0,rom=0;
	bool valid=false;
	std::array<uint8_t,16384> words;
	std::array<uint8_t,8192> collision;
	RemasterDungeonReplacementEvidence replacements;
	std::array<std::shared_ptr<const RemasterRoomDiagnostics>,2> sourceDiagnostics;
	std::array<std::shared_ptr<const std::array<uint8_t,4096>>,2> sourceAuthoredOffsets;
	RemasterFrame geometry;
	struct Local {std::array<int16_t,64> height;std::array<uint8_t,192> normals;RemasterTileRole role=RemasterTileRole::Unknown;bool hasHeight=false,hasNormals=false,ignoreTransform=false;};
	std::vector<Local> local;
	RemasterVisibleFaceTemplateCache faces;
	RemasterStaticWallOrderModel wallOrder;
	std::unique_ptr<std::array<int32_t,8192>> placementBases;
	std::array<uint64_t,64> boundaryRows{};
	bool hasBoundary=false;
	S9xRemasterVisibleFace::RoomBoundaryDatum currentBoundary;
	bool compact=false;
	bool matches(const RemasterDungeonFloorContext &c,uint64_t generation,
		const RemasterDungeonHeightMap &m0,const RemasterDungeonHeightMap &m1) const {
		return !RemasterRoomHeightTrace::current() && S9xRemasterStaticRoomEnabled() && c.verifiedAlttpRom &&
			c.indoors && c.module==7 && (!c.submodule || (c.shutterRasterAligned && S9xRemasterDungeonShutterHandler(c))) &&
			c.constructedMaps && c.collisionAttributes &&
			valid && room==c.roomIndex && profile==generation && rom==c.romIdentity &&
			replacements==c.replacementEvidence && sourceDiagnostics[0]==m0.roomDiagnostics && sourceDiagnostics[1]==m1.roomDiagnostics &&
			sourceAuthoredOffsets[0]==m0.authoredRoomOffsets && sourceAuthoredOffsets[1]==m1.authoredRoomOffsets &&
			!std::memcmp(words.data(),c.constructedMaps,words.size()) &&
			(c.currentRoomAppearance || !std::memcmp(collision.data(),c.collisionAttributes,collision.size()));
	}
	bool prepare(const RemasterDungeonFloorContext &c,const RemasterProfile &p,uint64_t generation,
		const RemasterDungeonHeightMap &m0,const RemasterDungeonHeightMap &m1,
		const RemasterDungeonFloorContext::Placement *t0,const RemasterDungeonFloorContext::Placement *t1,
		const S9xRemasterVisibleFace::RoomBoundaryDatum *boundary=nullptr,bool residentModel=false) {
		if((!residentModel && !S9xRemasterStaticRoomEnabled()) || !c.verifiedAlttpRom || !c.indoors || c.module!=7 ||
			(c.submodule && !(c.shutterRasterAligned && S9xRemasterDungeonShutterHandler(c))) ||
			!c.constructedMaps || !c.collisionAttributes || !m0.roomDiagnostics || !m1.roomDiagnostics)return false;
		if(compact==residentModel && matches(c,generation,m0,m1))return true;
		const double start=RemasterLightingTrace::now();
		compact=residentModel && c.currentRoomAppearance && !RemasterRoomHeightTrace::current();
		if(compact) {
			if(!c.dungeonTemplateData)return false;
			const RemasterDungeonFloorContext::Placement *tiles[]={t0,t1};
			const RemasterDungeonHeightMap *maps[]={&m0,&m1};
			currentBoundary=boundary?*boundary:S9xRemasterVisibleFace::roomBoundaryDatum(c.roomIndex,tiles,maps);
			wallOrder={};geometry={};local.clear();placementBases.reset();
			auto context=c;context.submodule=0;context.roomRasterAttested=false;
			S9xRemasterApplyVisibleDungeonFaces(geometry,context,t0,t1,m0,m1,&faces,generation,&wallOrder,true,-1,&currentBoundary,true);
			if(!faces.solved || !faces.solved->valid || faces.solved->room!=c.roomIndex)return false;
			std::copy_n(c.constructedMaps,words.size(),words.begin());std::copy_n(c.collisionAttributes,collision.size(),collision.begin());
			room=c.roomIndex;rom=c.romIdentity;profile=generation;replacements=c.replacementEvidence;
			sourceDiagnostics={m0.roomDiagnostics,m1.roomDiagnostics};valid=true;
			sourceAuthoredOffsets={m0.authoredRoomOffsets,m1.authoredRoomOffsets};
			std::fprintf(stderr,"STATIC_ROOM model room=%u build_ms=%.3f\n",unsigned(room),(RemasterLightingTrace::now()-start)*1000);
			return true;
		}
		geometry={};auto &f=geometry;f.width=512;f.height=1024;f.area.id=c.roomIndex;
		f.mainPixels.resize(512*1024);f.subPixels.resize(f.mainPixels.size());
		const RemasterDungeonFloorContext::Placement *tiles[]={t0,t1};
		boundaryRows.fill(0);hasBoundary=false;
		for(int bg=0;bg<2;bg++)for(int cell=0;cell<4096;cell++) {
			const auto &t=tiles[bg][cell];int at=(bg?0:8192)+cell*2,word=c.constructedMaps[at]|c.constructedMaps[at+1]<<8;
			if(t.surface==RemasterDungeonFloorContext::Surface::OutOfBounds) {
				boundaryRows[cell/64]|=UINT64_C(1)<<(cell%64);hasBoundary=true;
			}
			RemasterFrameTileInstance i;i.source=RemasterSourceType::Background;i.sourceIndex=bg;
			i.tileId={t.tileHash,1,4};i.tileNumber=word&1023;i.palette=(word>>10)&7;i.ppuPriority=(word>>13)&1;i.hFlip=t.hflip;i.vFlip=t.vflip;
			f.tileInstances.push_back(i);const uint32_t id=uint32_t(f.tileInstances.size());
			for(int y=0;y<8;y++)for(int x=0;x<8;x++) {
				auto &px=f.mainPixels[(bg*512+cell/64*8+y)*512+cell%64*8+x];px.instanceId=id;
				px.tilePixel=(t.vflip?7-y:y)*8+(t.hflip?7-x:x);px.owner=0x02000000|(bg<<16);
			}
		}
		S9xRemasterApplyProfileToFrame(p,f);
		auto context=c;context.backgroundScrollX=context.backgroundScrollY=0;
		context.submodule=0; // synthetic full room, not a live DMA/raster attestation
		S9xRemasterApplyDungeonHeightMap(f,context,m0,nullptr,nullptr,0);
		S9xRemasterApplyDungeonHeightMap(f,context,m1,nullptr,nullptr,1);
		f.scenePixels=f.mainPixels;
		wallOrder={};
		S9xRemasterApplyVisibleDungeonFaces(f,context,t0,t1,m0,m1,&faces,generation,&wallOrder,true,-1,boundary);
		placementBases.reset();
		if(!wallOrder.groups.empty()) {
			placementBases=std::make_unique<std::array<int32_t,8192>>();
			std::copy(m0.offsets.begin(),m0.offsets.end(),placementBases->begin());
			std::copy(m1.offsets.begin(),m1.offsets.end(),placementBases->begin()+4096);
		}
		local.clear();local.resize(f.tileInstances.size());
		std::map<RemasterTileContentId,const RemasterFrameAssetMetadata*> metadata;
		for(const auto &m:f.assetMetadata)metadata[m.tileId]=&m;
		for(size_t n=0;n<f.tileInstances.size();n++) {
			auto m=metadata.find(f.tileInstances[n].tileId);
			const auto g=S9xRemasterResolveFrameGeometry(m==metadata.end()?RemasterFrameAssetMetadata{}:*m->second,f,n);auto &l=local[n];
			l.height=g.height;l.normals=g.normalXyz;l.role=g.tileRole;l.hasHeight=g.hasHeight;l.hasNormals=g.hasNormals;l.ignoreTransform=g.normalIgnoreTileTransform;
		}
		// Only the scene surface is read after preparation. Do not retain the
		// full-room scratch rasters in every cached artwork state.
		std::vector<RemasterFramePixel>().swap(f.mainPixels);
		std::vector<RemasterFramePixel>().swap(f.subPixels);
		std::copy_n(c.constructedMaps,words.size(),words.begin());std::copy_n(c.collisionAttributes,collision.size(),collision.begin());
		room=c.roomIndex;rom=c.romIdentity;profile=generation;replacements=c.replacementEvidence;
		sourceDiagnostics={m0.roomDiagnostics,m1.roomDiagnostics};
		sourceAuthoredOffsets={m0.authoredRoomOffsets,m1.authoredRoomOffsets};
		valid=true;
		std::fprintf(stderr,"STATIC_ROOM scene room=%u build_ms=%.3f instances=%zu\n",unsigned(room),(RemasterLightingTrace::now()-start)*1000,f.tileInstances.size());
		return true;
	}
	void publish(RemasterFrame &f,const RemasterDungeonFloorContext &c,bool useRasterOrder=false,int8_t splitMain=-1,
		const RemasterDungeonFloorContext::Placement *t0=nullptr,const RemasterDungeonFloorContext::Placement *t1=nullptr) {
		const size_t width=f.width;
		if(!width)return;
		const bool shutter=S9xRemasterDungeonShutterHandler(c);
		const auto overlay=useRasterOrder?wallOrder.select(f,c,faces,splitMain,shutter?t0:nullptr,shutter?t1:nullptr):RemasterStaticWallOrderModel::Overlay{};
		auto *trace=RemasterRoomHeightTrace::current();
		std::set<int> orderedSceneChanges;
		std::unordered_map<uint64_t,uint32_t> clones;
		const size_t original=f.tileInstances.size();
		const unsigned scrollX=c.backgroundScrollX&511,scrollY=c.backgroundScrollY&511;
		const bool hasContexts=!f.contextGeometry.empty();
		const RemasterDungeonFloorContext::Placement *currentPlacements[]={t0,t1};
		auto raster=[&](std::vector<RemasterFramePixel> &pixels,bool scene=false) {
			// All layers use the same coordinate conversion as before. Walk the
			// rows explicitly so the hot loop doesn't divide twice per pixel.
			for(size_t row=0,y=scrollY;row<pixels.size();row+=width,y=(y+1)&511)
			for(size_t n=row,x=scrollX,end=row+std::min(width,pixels.size()-row);n<end;n++,x=(x+1)&511) {
				auto &px=pixels[n];if(!px.instanceId || px.instanceId>original || px.tilePixel>=64)continue;
				const auto &in=f.tileInstances[px.instanceId-1];if(in.source!=RemasterSourceType::Background || in.sourceIndex>1)continue;
				if(c.currentRoomAppearance && !S9xRemasterDungeonPresentationWordMatches(c,in,y/8*64+x/8))continue;
				if(!c.currentRoomAppearance && shutter && !S9xRemasterDungeonShutterRasterMatches(c,in,y/8*64+x/8))continue;
				// Movable obstacle overrides are actor-owned and remain per frame.
				if(in.hasPlacementHeight)continue;
				const auto &sp=geometry.scenePixels[(in.sourceIndex*512+y)*512+x];
				if(!sp.instanceId)continue;const auto &s=geometry.tileInstances[sp.instanceId-1];
				if(!s.hasAuthoredRoomBase && !S9xRemasterInstanceGeometryUnresolved(s) && !c.currentRoomAppearance &&
					hasContexts && f.contextGeometry.count(px.instanceId))continue;
				if(s.hasAuthoredRoomBase && !S9xRemasterDungeonPresentationWordMatches(c,in,y/8*64+x/8))continue;
				if(hasBoundary && !s.hasAuthoredRoomBase && local[sp.instanceId-1].role==RemasterTileRole::OutOfBounds)continue;
				if(s.tileNumber!=in.tileNumber || s.hFlip!=in.hFlip || s.vFlip!=in.vFlip || sp.tilePixel!=px.tilePixel)continue;
				// On a proved artwork-only refresh the immutable scene retains
				// equivalent geometry under its original identity. Attest the
				// occurrence against the current placement, not the old hash.
				if(s.hasAuthoredRoomBase || c.currentRoomAppearance || shutter) {
					const auto *current=currentPlacements[in.sourceIndex];
					if(current ? !(in.tileId==RemasterTileContentId{current[y/8*64+x/8].tileHash,1,4}) : !(s.tileId==in.tileId))continue;
				}
				uint64_t key=(uint64_t(px.instanceId)<<32)|sp.instanceId;auto found=clones.find(key);
				if(found==clones.end()) {
					const auto &l=local[sp.instanceId-1];
					auto copy=in;copy.shiftPlacementId=sp.instanceId;copy.heightOffset=s.heightOffset;copy.placementHeight=l.height;copy.hasPlacementHeight=l.hasHeight;
					copy.diagonalBandPhase=s.diagonalBandPhase;
					if(copy.diagonalBandPhase)f.schemaVersion=std::max(f.schemaVersion,49u);
					copy.hasAuthoredRoomBase=s.hasAuthoredRoomBase;
					if(copy.hasAuthoredRoomBase)f.schemaVersion=std::max(f.schemaVersion,48u);
					copy.geometryStatus=s.geometryStatus;copy.visualClaim=s.visualClaim;copy.placementTileRole=s.placementTileRole;
					copy.supportedFloorBase=s.supportedFloorBase;
					if(!copy.hasAuthoredRoomBase && !overlay.empty() && s.visualClaim.component>=0 && s.visualClaim.cell==y/8*64+x/8 &&
						(c.currentRoomAppearance || shutter || in.tileId==s.tileId) && in.palette==s.palette && copy.supportedFloorBase==255) {
						const int placement=in.sourceIndex*4096+s.visualClaim.cell;
						auto foundOrder=overlay.find(placement);
						if(foundOrder!=overlay.end() && !foundOrder->second.frame) {
							const auto &v=foundOrder->second;
							const int value=(*placementBases)[placement],physical=value==255?0:value;
							const int phase=std::abs(s.diagonalBandPhase),visualBase=v.base+phase;
							if(s.visualClaim.published || s.heightOffset-phase==physical) {
								const bool publish=v.status==RemasterVisualClaimStatus::Solved &&
									(!phase || (visualBase>=-32767 && visualBase<=32767 && visualBase!=255));
								copy.heightOffset=publish?visualBase:physical+phase;
								copy.visualClaim.status=v.status;copy.visualClaim.published=publish;
								if(trace && scene && copy.heightOffset!=s.heightOffset && orderedSceneChanges.insert(placement).second)
									trace->add(RemasterRoomHeightTrace::VisualPublish,placement,-1,copy.heightOffset,s.heightOffset,
										"Static raster ordering: selected scene base changed (new, old)");
							}
						}
					}
					if(copy.geometryStatus==RemasterOccurrenceGeometryStatus::Inherit) {copy.geometryStatus=RemasterOccurrenceGeometryStatus::Resolved;copy.placementTileRole=l.role;}
					// A normal-only occurrence override does not own a height datum.
					// Preserve that channel while applying the solved placement base.
					if(S9xRemasterInstanceGeometryUnresolved(copy)) {
						copy.hasPlacementHeight=copy.hasPlacementNormals=copy.hasPlacementOcclusion=copy.placementNormalIgnoreTileTransform=false;
						copy.hasAuthoredRoomBase=false;
						copy.diagonalBandPhase=0;
						copy.placementTileRole=RemasterTileRole::Unknown;
					} else if(!c.currentRoomAppearance && !in.hasPlacementNormals) {
						copy.placementNormalXyz=l.normals;copy.hasPlacementNormals=l.hasNormals;
						copy.placementNormalIgnoreTileTransform=l.ignoreTransform;
					}
					// Raster picking uses the projected instance ID. Keep the source's
					// verified location; the room projection only changes its geometry.
					const auto location=f.contextLocations.find(px.instanceId);
					if(location!=f.contextLocations.end())
						f.contextLocations.emplace(uint32_t(f.tileInstances.size()+1),location->second);
					if((c.currentRoomAppearance || copy.hasAuthoredRoomBase) && hasContexts) {
						const auto selected=f.contextGeometry.find(px.instanceId);
						if(selected!=f.contextGeometry.end())f.contextGeometry.emplace(uint32_t(f.tileInstances.size()+1),selected->second);
					}
					f.tileInstances.push_back(copy);found=clones.emplace(key,uint32_t(f.tileInstances.size())).first;
				}
				px.instanceId=found->second;
			}
		};
		raster(f.scenePixels,true);raster(f.mainPixels);raster(f.subPixels);for(auto &r:f.observedBgPixels)raster(r);
		if(hasBoundary && t0 && t1) {
			const RemasterDungeonFloorContext::Placement *tiles[]={t0,t1};
			// Look up only live instances encountered on a matching OOB tile run.
			// Metadata is immutable during projection; never retain occurrence
			// pointers across clone allocations or cache sources across frames.
			std::map<RemasterTileContentId,const RemasterFrameAssetMetadata *> metadata;
			for(const auto &m:f.assetMetadata)metadata[m.tileId]=&m;
			std::unordered_map<uint32_t,RemasterVisibleFaceSource> sources;
			std::array<std::pair<uint32_t,const RemasterVisibleFaceSource *>,8> last{};
			S9xRemasterPublishRoomBoundary(f,c,original,[&](uint32_t id,size_t slot) -> const RemasterVisibleFaceSource & {
				auto &hot=last[slot];if(hot.first==id)return *hot.second;
				auto found=sources.find(id);
				if(found==sources.end()) {
					const auto m=metadata.find(f.tileInstances[id-1].tileId);
					found=sources.emplace(id,S9xRemasterVisibleFaceSourceAt(f,id,m==metadata.end()?nullptr:m->second)).first;
				}
				hot={id,&found->second};return found->second;
			},[&](int bg,int cell,int x,int y) {
				const auto &tile=tiles[bg][cell];
				if(tile.surface!=RemasterDungeonFloorContext::Surface::OutOfBounds)return RemasterRoomBoundaryCell{};
				const auto &sp=geometry.scenePixels[(bg*512+y)*512+x];
				if(!sp.instanceId || geometry.tileInstances[sp.instanceId-1].hasAuthoredRoomBase)return RemasterRoomBoundaryCell{};
				const auto &i=geometry.tileInstances[sp.instanceId-1];
				if(i.visualClaim.status==RemasterVisualClaimStatus::NotEvaluated)return RemasterRoomBoundaryCell{};
				const int at=(bg?0:8192)+2*cell;
				RemasterVisibleFaceSolvedCell claim;claim.status=i.visualClaim.status;claim.component=i.visualClaim.component;
				return RemasterRoomBoundaryCell{&tile,uint16_t(words[at]|words[at+1]<<8),claim,i.heightOffset};
			},false,false,&boundaryRows);
		}
	}

	// Resident path has already projected the physical BGs with the same live
	// map consumer in either mode. These claims annotate only the matched
	// producer; a visual equation may change the lighting scene, not stock BGs.
	void publishResident(RemasterFrame &f,const RemasterDungeonFloorContext &c,
		const RemasterDungeonHeightMap &m0,const RemasterDungeonHeightMap &m1,
		const RemasterDungeonFloorContext::Placement *t0,const RemasterDungeonFloorContext::Placement *t1,
		bool useRasterOrder,int8_t splitMain) {
		if(!compact || !f.width || !t0 || !t1 || !faces.solved || !faces.solved->valid)return;
		const auto &solved=faces.solved->cells;
		const auto overlay=useRasterOrder?wallOrder.select(f,c,faces,splitMain,t0,t1):RemasterStaticWallOrderModel::Overlay{};
		using Surface=RemasterDungeonFloorContext::Surface;
		const RemasterDungeonFloorContext::Placement *tiles[]={t0,t1};
		const RemasterDungeonHeightMap *maps[]={&m0,&m1};
		// Select only on the original receiver raster. A clone appended for an
		// earlier pixel is not a valid input to this frame's source decision.
		std::vector<RemasterFramePixel> selected;
		if(!f.scenePixels.empty()) {
			RemasterFrameHeightResolver resolver(f);selected.resize(f.scenePixels.size());
			for(size_t n=0;n<selected.size();++n) {
				const auto &px=f.scenePixels[n];if(!px.instanceId || px.instanceId>f.tileInstances.size())continue;
				const auto &i=f.tileInstances[px.instanceId-1];if(i.source!=RemasterSourceType::Background || i.sourceIndex>1)continue;
				const unsigned x=(c.backgroundScrollX+n%f.width)&511,y=(c.backgroundScrollY+n/f.width)&511;
				if(solved[i.sourceIndex][y/8*64+x/8].status!=RemasterVisualClaimStatus::Solved)continue;
				selected[n]=resolver.selectHeight(f,n).donors[size_t(RemasterMetadataChannel::Height)];
			}
		}
		std::unordered_map<RemasterVisibleFaceCloneKey,uint32_t,RemasterVisibleFaceCloneHash> clones;
		const size_t original=f.tileInstances.size();
		for(auto *r:{&f.scenePixels,&f.mainPixels,&f.subPixels,
			&f.observedBgPixels[0],&f.observedBgPixels[1],&f.observedBgPixels[2],&f.observedBgPixels[3]}) {
			const bool scene=r==&f.scenePixels;
			for(size_t n=0;n<r->size();++n) {
				auto &px=(*r)[n];if(!px.instanceId || px.instanceId>original || px.tilePixel>=64)continue;
				const auto &i=f.tileInstances[px.instanceId-1];
				if(i.source!=RemasterSourceType::Background || i.sourceIndex>1 || S9xRemasterInstanceGeometryUnresolved(i))continue;
				const int bg=i.sourceIndex,x=(c.backgroundScrollX+n%f.width)&511,y=(c.backgroundScrollY+n/f.width)&511,cell=y/8*64+x/8;
				if(maps[bg]->hasAuthoredRoomOffset(cell) || maps[bg]->unresolvedDoorPlacement(cell))continue;
				const auto &tile=tiles[bg][cell];
				const auto &base=solved[bg][cell];
				if(base.status==RemasterVisualClaimStatus::NotEvaluated || tile.surface==Surface::OutOfBounds ||
					!(base.mask&(UINT64_C(1)<<px.tilePixel)) || !(tile.opaqueMask&(UINT64_C(1)<<px.tilePixel)) ||
					!S9xRemasterDungeonPresentationWordMatches(c,i,cell) || !(i.tileId==RemasterTileContentId{tile.tileHash,1,4}) ||
					px.tilePixel!=((i.vFlip?7-y%8:y%8)*8+(i.hFlip?7-x%8:x%8)))continue;
				const auto found=overlay.find(bg*4096+cell);const auto &v=found==overlay.end()||base.frame?base:found->second;
				int physical=maps[bg]->offsets[cell];bool conflict=false;
				if(v.frame) {
					physical=255;
					for(const auto &a:maps[bg]->doorframeAttachments)if(a.cell==cell && a.visible && (a.mask&(UINT64_C(1)<<px.tilePixel))) {
						conflict|=physical!=255 && physical!=a.base;physical=a.base;
					}
				}
				const int phase=std::abs(i.diagonalBandPhase),visualBase=v.base+phase;
				const bool publish=scene && selected[n].instanceId==px.instanceId && selected[n].tilePixel==px.tilePixel &&
					v.status==RemasterVisualClaimStatus::Solved && !conflict && i.heightOffset-phase==(physical==255?0:physical) &&
					(!i.hasPlacementHeight || i.diagonalBandPhase<0) && !f.contextGeometry.count(px.instanceId) && i.supportedFloorBase==255 &&
					(!phase || (visualBase>=-32767 && visualBase<=32767 && visualBase!=255));
				const int offset=publish?visualBase:i.heightOffset;
				const RemasterVisibleFaceCloneKey key{px.instanceId,cell,offset,publish};
				auto clone=clones.find(key);
				if(clone==clones.end()) {
					auto copy=i;copy.heightOffset=offset;copy.visualClaim={v.status,v.mask,cell,v.component,publish};
					const uint32_t id=uint32_t(f.tileInstances.size()+1);
					if(const auto a=f.contextLocations.find(px.instanceId);a!=f.contextLocations.end())f.contextLocations.emplace(id,a->second);
					if(const auto a=f.contextGeometry.find(px.instanceId);a!=f.contextGeometry.end())f.contextGeometry.emplace(id,a->second);
					f.tileInstances.push_back(copy);clone=clones.emplace(key,id).first;
				}
				px.instanceId=clone->second;
			}
		}
		if(!currentBoundary.sheets)return;
		std::unordered_map<uint32_t,RemasterVisibleFaceSource> sources;
		S9xRemasterPublishRoomBoundary(f,c,original,[&](uint32_t id,size_t) -> const RemasterVisibleFaceSource & {
			const auto found=sources.find(id);if(found!=sources.end())return found->second;
			return sources.emplace(id,S9xRemasterVisibleFaceSourceAt(f,id,S9xRemasterFrameMetadataForTile(f,f.tileInstances[id-1].tileId))).first->second;
		},[&](int bg,int cell,int,int) {
			if(maps[bg]->hasAuthoredRoomOffset(cell) || maps[bg]->unresolvedDoorPlacement(cell))return RemasterRoomBoundaryCell{};
			const auto &tile=tiles[bg][cell];if(tile.surface!=Surface::OutOfBounds)return RemasterRoomBoundaryCell{};
			const int off=(bg?0:8192)+2*cell;auto claim=solved[bg][cell];claim.status=currentBoundary.status;
			return RemasterRoomBoundaryCell{&tile,uint16_t(words[off]|words[off+1]<<8),claim,currentBoundary.base};
		},false);
	}
};
#endif
