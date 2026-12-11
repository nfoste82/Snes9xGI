// Production EndFrame -> producer-owned paused handoff -> editor refresh.
#include "../runtime/sprite_obstacle_replay.h"
#include "../runtime/lighting_field_cache.h"
#include "../runtime/obstacle_group_editor.h"
#include <cassert>
#include <iostream>
#include <unistd.h>
uint32_t *S9xRemasterCurrentOwners=nullptr;
uint32_t S9xRemasterCurrentOwner=0;

static void test(bool resident)
{
	S9xRemasterInvalidateDungeonContinuity();
	auto maps=std::make_unique<std::array<uint8_t,16384>>();
	auto graphics=std::make_unique<std::array<uint8_t,65536>>();
	auto attrs=std::make_unique<std::array<uint8_t,8192>>();
	auto templates=std::make_unique<std::array<uint8_t,12876>>();
	uint8_t indices[64]={}; const RemasterTileContentId floor{S9xRemasterHashTile(4,indices),1,4}, obj{123,1,4};
	RemasterProfile profile; profile.gameTitle="paused regression";profile.upperFloorHeight=50;
	profile.romSha256="66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb";
	profile.assets[floor].tileId=floor; profile.assets[floor].hasHeight=true;
	profile.assetGroups["dungeon_floor"].tileIds={floor};
	auto &asset=profile.assets[obj]; asset.tileId=obj; asset.hasHeight=asset.hasNormals=true;
	for(int p=0;p<64;p++){asset.height[p]=int16_t(p/8+17);asset.normalXyz[p*3]=128;asset.normalXyz[p*3+1]=128;asset.normalXyz[p*3+2]=255;}
	RemasterObstacleGroup group; group.name="two_cells"; group.spriteAssembly=true;
	group.members={{obj,0,0,1,false,false,true},{obj,1,0,-1,false,false,true}};
	profile.obstacleGroups={group};
	const RemasterTileContentId secondObj{125,1,4};
	if(resident){auto copy=asset;copy.tileId=secondObj;profile.assets[secondObj]=copy;
		auto &m=profile.obstacleGroups[0].members;m[1].tileId=secondObj;m[0].hflip=m[0].vflip=m[1].hflip=true;}
	RemasterDungeonFloorContext context; context.verifiedAlttpRom=context.indoors=context.groundedEvidence=true;
	context.roomIndex=0x51;context.module=7;context.linkX=context.linkY=80;context.constructedMaps=maps->data();
	std::fill(attrs->begin()+4096,attrs->end(),1); // Only one observed gameplay plane.
	context.collisionAttributes=attrs->data();context.graphics=graphics->data();context.dungeonTemplateData=templates->data();
	context.hasTerrainActors=context.hasObstacleActors=true;
	if(resident) {
		context.ingress.available=true;
		context.attributeConstructionState=5;
		context.romIdentity=123;
		context.replacementEvidence.available=true;
		context.replacementEvidence.room=context.roomIndex;
		context.shutterRasterAligned=true;
		(*attrs)[100]=0x20;
		context.obstacleActors[0]={15,12,0xee,9,0,1,32,2,0,true};
		context.terrainOam[0]={47,28,0x2c,0x71,2};
	}
	RemasterAreaContext area;area.id=0x51;
	S9xRemasterSetProfile(profile);S9xRemasterSetLiveFramesEnabled(true);
	auto &state=S9xRemasterState(); uint16_t screen[1024]={};
	auto endFrame=[&] {
		S9xRemasterBeginFrame(1024,32,32,32);
		RemasterFrameTileInstance instance; instance.tileId=obj; instance.source=RemasterSourceType::Object;
		instance.sourceIndex=20;auto second=instance;second.sourceIndex=21;
		if(resident) {
			// Controlled, wire-valid occurrence samples supplied to EndFrame; not
			// a claim that this native room's OAM produces placement overrides.
			second.tileId=secondObj;
			instance.hFlip=instance.vFlip=second.hFlip=true;
			for(auto *a:{&instance,&second}) {
				a->geometryStatus=RemasterOccurrenceGeometryStatus::Resolved;
				a->placementTileRole=RemasterTileRole::Obstacle;
				a->hasPlacementHeight=a->hasPlacementNormals=true;
				for(int p=0;p<64;p++) {
					a->placementHeight[p]=p-63;
					a->placementNormalXyz[p*3]=255;a->placementNormalXyz[p*3+1]=p==63?255:128;a->placementNormalXyz[p*3+2]=255;
				}
				assert(S9xRemasterValidOccurrenceGeometry(*a));
			}
			instance.placementNormalIgnoreTileTransform=instance.hasPlacementOcclusion=true;
			instance.placementOcclusion[63]=234; // Neighboring canonical pixel explicitly zero.
		}
		state.tileInstances={instance,second};
		RemasterFrameTileInstance bg;bg.source=RemasterSourceType::Background;bg.sourceIndex=1;bg.tileId=floor;
		state.tileInstances.push_back(bg);state.subInstanceIds[0]=3;state.subTilePixels[0]=0;
		if(resident){RemasterFrameTileInstance unrelated;unrelated.source=RemasterSourceType::Object;
			unrelated.tileId=obj;unrelated.tileId.hash++;unrelated.sourceIndex=22;unrelated.heightOffset=-9;
			state.tileInstances.push_back(unrelated);state.mainInstanceIds[0]=4;state.mainOwners[0]=0x03160000;state.mainTilePixels[0]=0;}
		for(int y=8;y<16;y++)for(int x=8;x<24;x++) {
			int p=y*32+x;const auto &a=state.tileInstances[(x-8)/8];
			state.mainOwners[p]=0x01000000;state.mainInstanceIds[p]=1+(x-8)/8;
			state.mainTilePixels[p]=(a.vFlip?15-y:y-8)*8+(a.hFlip?7-x%8:x%8);
		}
		S9xRemasterEndFrame(screen,32,32,32,nullptr,&context,nullptr,&area);
	};
	endFrame();const auto *live=S9xRemasterCompletedFrame();
	assert(live && live->spriteObstacleSupport);
	if(resident) {
		assert(state.dungeonStructure && live->spriteObstacleSupport->residentDatums);
		// A current solid changes contact, not the immutable supporting base.
		const auto structure=state.dungeonStructure.get();
		(*attrs)[64+1]=1;
		endFrame();live=S9xRemasterCompletedFrame();
		assert(state.dungeonStructure.get()==structure && live->spriteObstacleSupport->residentDatums);
		assert(live->spriteObstacleSupport->residentDatums->floor[0][65].status==RemasterDungeonDatumStatus::Solved);
		assert(live->spriteObstacleSupport->cells[65].planeBase==255);
		assert(live->spriteObstacleSupport->residentDatums->floor[0][100].status==RemasterDungeonDatumStatus::NonGeometric);
		assert(live->spriteObstacleSupport->residentDatums->floor[1][100].status==RemasterDungeonDatumStatus::Unknown);
		(*attrs)[4096+100]=0; // Newly reachable in live attributes is not initial proof.
		context.submodule=5;
		endFrame();live=S9xRemasterCompletedFrame();
		assert(state.dungeonStructure.get()==structure && live->spriteObstacleSupport && live->spriteObstacleSupport->residentDatums);
		assert(live->spriteObstacleSupport->context.submodule==5 && live->spriteObstacleSupport->cells[4096+100].planeBase==255);
		char dir[]="/private/var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode/resident-obstacle-XXXXXX";
		assert(mkdtemp(dir)); const std::string root=std::string(dir)+"/frame.s9xrmf";
		using namespace RemasterSpriteSupportPacket;
		RemasterFrame reopened;Status status;
		assert(S9xWriteRemasterFrame(*live,root));
		assert(S9xRemasterReadActorReplayFrame(root,reopened,status) && status==Status::LegacyUncertified && !reopened.spriteObstacleSupport);
		auto deleted=profile;deleted.obstacleGroups.clear();
		auto refresh=[&](const auto &p){S9xRemasterApplyProfileToFrame(p,reopened);S9xRemasterApplySpriteObstacles(reopened,p,nullptr,nullptr);};
		assert(reopened.tileInstances[0].heightOffset==8);
		const int unrelated=reopened.tileInstances[3].heightOffset;
		const auto inactive=[](const RemasterFrame &f,size_t i) {
			const auto &a=f.tileInstances[i];
			assert(S9xRemasterInstanceGeometryUnresolved(a) && a.heightOffset==0 && S9xRemasterValidOccurrenceGeometry(a));
			assert(!a.hasPlacementNormals && !a.hasPlacementOcclusion && !a.placementNormalIgnoreTileTransform);
		};
		refresh(deleted);refresh(profile);inactive(reopened,0);inactive(reopened,1);
		assert(reopened.tileInstances[3].geometryStatus==RemasterOccurrenceGeometryStatus::Inherit && reopened.tileInstances[3].heightOffset==unrelated);
		S9xRemasterRequestFrameCapture(root,1);endFrame();live=S9xRemasterCompletedFrame();
		const std::string path=state.lastWrittenCapturePath;
		std::ifstream captured(path,std::ios::binary);assert(captured);
		const std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(captured),{}};
		assert(!write(path,bytes,*live,profile)); // exclusive, never overwrite evidence
		auto incompatible=profile;incompatible.upperFloorHeight++;
		assert(!write(root,bytes,*live,incompatible)); // cannot pin occurrence data to another profile
		assert(S9xRemasterReadActorReplayFrame(path,reopened,status) && status==Status::Resident);
		assert(reopened.spriteObstacleSupport && reopened.spriteObstacleSupport->residentDatums &&
			reopened.spriteObstacleSupport->residentDatums->floor[0][65].base==0);
		const auto &s=*live->spriteObstacleSupport,&r=*reopened.spriteObstacleSupport;
		assert(s.residentDatums->floor==r.residentDatums->floor && s.residentDatums->threshold==r.residentDatums->threshold &&
			s.liveAttributes==r.liveAttributes);
		assert(r.context.submodule==5 && r.context.obstacleActors[0].hasMotion && r.context.obstacleActors[0].plane==1 &&
			r.context.obstacleActors[0].xSubpixel==32 && r.context.terrainOam[0].flags==0x71 && !r.context.graphics);
		assert(s.hiddenChildren.size()==r.hiddenChildren.size() && !s.hiddenChildren.empty());
		for(size_t i=0;i<s.hiddenChildren.size();i++){
			const auto fields=[](const auto &v){return std::tie(v.x,v.y,v.slot,v.id,v.h,v.v);};
			assert(fields(s.hiddenChildren[i])==fields(r.hiddenChildren[i]));
		}
		for(size_t i=0;i<s.cells.size();i++){
			const auto fields=[](const auto &v){return std::tie(v.component,v.base,v.planeBase,v.observed,v.wall,v.conflict,v.semanticFloorSupport);};
			assert(fields(s.cells[i])==fields(r.cells[i]));
		}
		RemasterLightingFieldCache before,after;
		before.update(*live,false);
		auto sync=[&](const RemasterProfile &p){S9xRemasterApplyProfileToFrame(p,reopened);S9xRemasterApplySpriteObstacles(reopened,p,nullptr,nullptr);after.update(reopened,false);};
		const size_t left=8*32+8,right=8*32+16;
		assert(before.height[left*2]==8.f/255 && before.height[(left+1)*2]==7.f/255 && before.height[right*2]==-64.f/255);
		assert(before.authoredNormals[left] && before.surface[left*4+1]>0.57f && before.surface[left*4+2]>0.57f);
		assert(before.authoredNormals[right] && before.surface[right*4+1]<-0.70f);
		assert(before.occlusion[left*2]==234 && before.occlusion[(left+1)*2]==0 && before.occlusion[right*2]==255);
		const auto checkFields=[&](const RemasterLightingFieldCache &f) {
			std::cerr<<"actor CPU (8,8): Z="<<f.height[left*2]*255<<" Nx="<<f.surface[left*4+1]
				<<" Ny="<<f.surface[left*4+2]<<" mask="<<int(f.occlusion[left*2])<<'\n';
			assert(before.height==f.height && before.surface==f.surface && before.occlusion==f.occlusion && before.authoredNormals==f.authoredNormals);
		};
		const auto checkActive=[&](const RemasterFrame &f) {
			for(size_t i:{0,1}) {
				const auto &a=f.tileInstances[i],&original=live->tileInstances[i];
				assert(a.geometryStatus==RemasterOccurrenceGeometryStatus::Resolved && a.heightOffset==original.heightOffset);
				assert(a.hasPlacementHeight && a.placementHeight==original.placementHeight);
				assert(a.hasPlacementNormals && a.placementNormalXyz==original.placementNormalXyz);
				assert(a.hasPlacementOcclusion==(i==0) && a.placementNormalIgnoreTileTransform==(i==0));
				if(i==0)assert(a.placementOcclusion==original.placementOcclusion);
			}
			const auto &other=f.tileInstances[3];
			assert(other.sourceIndex==22 && other.geometryStatus==RemasterOccurrenceGeometryStatus::Inherit && other.heightOffset==unrelated);
		};
		const auto checkInactiveSample=[&](size_t p) {
			assert(!after.height[p*2+1] && !after.occlusion[p*2] && !after.occlusion[p*2+1]);
			// Unresolved actors can still show asset normals, not placement overrides.
			assert(std::abs(after.surface[p*4+1])<0.01f && std::abs(after.surface[p*4+2])<0.01f);
		};
		sync(profile);
		checkFields(after);checkActive(reopened);
		for(int i=0;i<2;i++) {
			sync(deleted);sync(deleted);inactive(reopened,0);inactive(reopened,1);checkInactiveSample(left);checkInactiveSample(right);
			std::vector<uint8_t> wire;assert(S9xSerializeRemasterFrame(reopened,wire));
			RemasterFrame decoded;assert(S9xDeserializeRemasterFrame(wire,decoded));inactive(decoded,0);inactive(decoded,1);
			sync(profile);checkFields(after);checkActive(reopened);
		}
		auto removed=profile;removed.obstacleGroups[0].members.pop_back();sync(removed);
		assert(reopened.tileInstances[0].geometryStatus==RemasterOccurrenceGeometryStatus::Resolved && after.occlusion[left*2]==234);
		inactive(reopened,1);checkInactiveSample(right);sync(profile);checkFields(after);checkActive(reopened);
		auto conflict=profile;auto conflictingGroup=conflict.obstacleGroups[0];conflictingGroup.name="conflict";conflictingGroup.members[0].z++;
		conflict.obstacleGroups.push_back(conflictingGroup);sync(conflict);
		assert(reopened.tileInstances[0].geometryStatus==RemasterOccurrenceGeometryStatus::Conflict);
		inactive(reopened,0);inactive(reopened,1);checkInactiveSample(left);checkInactiveSample(right);
		sync(profile);checkFields(after);checkActive(reopened);
		auto paused=*live;
		auto pauseSync=[&](const RemasterProfile &p){S9xRemasterApplyProfileToFrame(p,paused);S9xRemasterApplySpriteObstacles(paused,p,nullptr,nullptr);after.update(paused,false);};
		pauseSync(removed);inactive(paused,1);checkInactiveSample(right);
		pauseSync(deleted);inactive(paused,0);checkInactiveSample(left);
		pauseSync(profile);checkFields(after);checkActive(paused);
		pauseSync(incompatible);inactive(paused,0);inactive(paused,1);checkInactiveSample(left);checkInactiveSample(right);
		pauseSync(profile);checkFields(after);checkActive(paused);
		auto edited=profile;edited.obstacleGroups[0].members[0].z=-3;sync(edited);
		assert(reopened.tileInstances[0].heightOffset==-24 && after.height[left*2]==-24.f/255 && after.occlusion[left*2]==234);
		sync(incompatible);
		inactive(reopened,0);inactive(reopened,1);checkInactiveSample(left);checkInactiveSample(right);
		auto lightingEdit=profile;lightingEdit.originalSceneContribution=0.25f;sync(lightingEdit);
		checkFields(after);checkActive(reopened);
		context.roomIndex=0x61;context.submodule=0;endFrame();sync(profile);
		checkFields(after);checkActive(reopened);
		RemasterFrame changed;assert(S9xDeserializeRemasterFrame(bytes,changed));changed.area.id=0x61;
		auto other=bytes;other.back()^=1;
		assert(restore(path,other,changed)==Status::Invalid && !changed.spriteObstacleSupport);
		assert(restore(path,bytes,changed)==Status::Invalid && !changed.spriteObstacleSupport);
		assert(!S9xRemasterReconstructLegacySpriteObstacleSupport(path,reopened,profile));
		std::ofstream(path+suffix,std::ios::binary|std::ios::app).put('X');
		assert(S9xRemasterReadActorReplayFrame(path,reopened,status) && status==Status::Invalid && !reopened.spriteObstacleSupport);
		sync(profile);inactive(reopened,0);inactive(reopened,1);checkInactiveSample(left);checkInactiveSample(right);
		sync(deleted);sync(profile);inactive(reopened,0);inactive(reopened,1);
		for(const char *s:{"",suffix,".profile.toml",".dungeon.json",".dungeon-input.bin",".dungeon-templates.bin",
			".terrain-input.bin",".sprite-input.bin",".dungeon-ingress.bin",".replacement-input.bin"})std::remove((path+s).c_str());
		std::remove(root.c_str());rmdir(dir);
		std::cout<<"PASS certified EndFrame disk reopen and retained pause: exact local overrides recover after compatible edits; missing, corrupt and incompatible support fail closed\n";
		return;
	}
	for(size_t i=0;i<2;i++)assert(live->tileInstances[i].geometryStatus==RemasterOccurrenceGeometryStatus::Resolved);
	RemasterLightingFieldCache before;before.update(*live,false);
	assert(before.height[(8*32+8)*2+1]);
	// Same copy used by the native dispatch handoff. No mutable producer pointers.
	auto paused=std::make_shared<RemasterFrame>(*live);
	assert(paused->spriteObstacleSupport==live->spriteObstacleSupport);
	std::vector<uint8_t> bytes;assert(S9xSerializeRemasterFrame(*live,bytes));
	RemasterFrame reopened;assert(S9xDeserializeRemasterFrame(bytes,reopened));assert(!reopened.spriteObstacleSupport);
	S9xRemasterApplyProfileToFrame(profile,reopened);S9xRemasterApplySpriteObstacles(reopened,profile,nullptr,nullptr);
	assert(S9xRemasterInstanceGeometryUnresolved(reopened.tileInstances[0])); // Original failure reproduced.
	assert(state.completedDungeonEvidence);
	const auto &e=*state.completedDungeonEvidence;
	assert(e.context.constructedMaps!=context.constructedMaps && !e.context.retainedOutgoingMaps);
	char directory[]="/private/var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode/paused-obstacle-XXXXXX";
	assert(mkdtemp(directory));const std::string path=std::string(directory)+"/frame.s9xrmf";
	assert(S9xWriteRemasterFrame(*paused,path));
	S9xRemasterWriteDungeonCaptureEvidence(path,e.context,*state.completedEvidenceProfile,nullptr,e.key,e.epoch,e.publishable);
	assert(S9xRemasterReconstructLegacySpriteObstacleSupport(path,reopened,profile));
	S9xRemasterApplyProfileToFrame(profile,reopened);S9xRemasterApplySpriteObstacles(reopened,profile,nullptr,nullptr);
	RemasterLightingFieldCache fromDisk;fromDisk.update(reopened,false);assert(before.height==fromDisk.height);
	for(const char *suffix:{"",".profile.toml",".dungeon.json",".dungeon-input.bin",".dungeon-templates.bin",".terrain-input.bin",".sprite-input.bin"})std::remove((path+suffix).c_str());
	rmdir(directory);
	context.roomIndex=0x61;attrs->fill(1); // New live state cannot contaminate paused support.
	S9xRemasterApplyProfileToFrame(profile,*paused);S9xRemasterApplySpriteObstacles(*paused,profile,nullptr,nullptr);
	RemasterLightingFieldCache after;after.update(*paused,false);
	assert(before.height==after.height && before.surface==after.surface && before.authoredNormals==after.authoredNormals);
	for(int iteration=0;iteration<3;iteration++) {
		auto edited=profile;std::string error;
		assert(S9xRemasterObstacleEditorSetMemberZ(edited.obstacleGroups[0],{0},-3,"two_cells",error));
		S9xRemasterApplyProfileToFrame(edited,*paused);S9xRemasterApplySpriteObstacles(*paused,edited,nullptr,nullptr);
		assert(paused->tileInstances[0].heightOffset==-24 && paused->tileInstances[1].heightOffset==-8);
		S9xRemasterApplyProfileToFrame(profile,*paused);S9xRemasterApplySpriteObstacles(*paused,profile,nullptr,nullptr);
		after.update(*paused,false);assert(before.height==after.height);
	}
	std::cout<<"PASS production EndFrame -> paused packet -> Sync: 128 effective-height/normal pixels unchanged; stripped-support failure reproduced; exact bulk Z refresh/undo and newer-state isolation\n";
}

int main(){test(false);test(true);}
