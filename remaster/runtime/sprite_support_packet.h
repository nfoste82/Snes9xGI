// Versioned resident actor evidence alongside an unchanged historical S9XRMF.
#ifndef _REMASTER_SPRITE_SUPPORT_PACKET_H_
#define _REMASTER_SPRITE_SUPPORT_PACKET_H_
#include "sprite_obstacle.h"

namespace RemasterSpriteSupportPacket {
using namespace RemasterFrameSerialization;
inline constexpr char suffix[]=".actor-support.bin";
inline constexpr uint8_t magic[]={'S','9','X','A','C','T','1',0};
inline constexpr uint8_t datumMagic[]={'S','9','X','A','C','T','2',0};
inline constexpr size_t maxBytes=300*1024;
inline constexpr char rom[]="66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb";

inline bool scope(const RemasterFrame &frame,const RemasterDungeonFloorContext &c)
{
	return frame.profileRomSha256==rom && frame.area.id<320 && frame.area.id==c.roomIndex &&
		c.module==7 && !c.collisionMode && !c.roomTransitionFlags &&
		(c.submodule ? S9xRemasterDungeonShutterHandler(c) : !c.constructionPhase);
}

inline bool write(const std::string &path,const std::vector<uint8_t> &packet,
	const RemasterFrame &frame,const RemasterProfile &profile)
{
	const auto &s=frame.spriteObstacleSupport;
	if(!s || !s->residentDatums)return true; // Legacy/unsupported packet, no certificate.
	const auto &c=s->context;
	const uint64_t profilePin=S9xRemasterSpriteSupportProfilePin(profile);
	if(!scope(frame,c) || profile.romSha256!=rom || !profilePin || !s->liveAttributesAvailable ||
		s->hiddenChildren.size()>512 || (s->restoredProfilePin && s->restoredProfilePin!=profilePin) ||
		(s->hasOverrideProducerProfilePin && s->overrideProducerProfilePin!=profilePin))return false;
	std::vector<uint8_t> b(std::begin(magic),std::end(magic));
	for(const auto *d:{&s->residentDatums->floor,&s->residentDatums->threshold})
		for(const auto &plane:*d)for(const auto &v:plane)
			if(v.status==RemasterDungeonDatumStatus::UnresolvedRoomDatum)b[6]='2';
	U64(b,packet.size());U64(b,S9xRemasterSpriteSupportDigest(packet.data(),packet.size()));U64(b,profilePin);
	U64(b,c.romIdentity);
	for(uint16_t v:{c.roomIndex,c.previousRoomIndex,c.backgroundScrollX,c.backgroundScrollY,c.actorScrollX,c.actorScrollY})U16(b,v);
	for(uint8_t v:{c.module,c.submodule,c.constructionPhase,c.savedModule,c.roomTransitionFlags,c.collisionMode})U8(b,v);
	U8(b,c.hasTerrainActors | (c.hasObstacleActors<<1));
	for(const auto &a:c.obstacleActors) {
		U16(b,a.x);U16(b,a.y);
		for(uint8_t v:{a.type,a.state,a.z,a.plane,a.xSubpixel,a.xVelocity,a.yVelocity,uint8_t(a.hasMotion)})U8(b,v);
	}
	for(const auto &o:c.terrainOam){U16(b,o.x);U8(b,o.y);U8(b,o.name);U8(b,o.flags);U8(b,o.size);}
	for(const auto *d:{&s->residentDatums->floor,&s->residentDatums->threshold})
		for(const auto &plane:*d)for(const auto &v:plane){U32(b,v.base);U32(b,v.owner);U8(b,uint8_t(v.status));}
	b.insert(b.end(),s->liveAttributes.begin(),s->liveAttributes.end());
	for(const auto &v:s->cells){
		U32(b,v.component);U32(b,v.base);U32(b,v.planeBase);
		U8(b,v.observed | (v.wall<<1) | (v.conflict<<2) | (v.semanticFloorSupport<<3));
	}
	U16(b,s->hiddenChildren.size());
	for(const auto &h:s->hiddenChildren) {
		U32(b,h.x);U32(b,h.y);U8(b,h.slot);TileId(b,h.id);U8(b,h.h | (h.v<<1));
	}
	U64(b,S9xRemasterSpriteSupportDigest(b.data(),b.size()));
	const std::string destination=path+suffix;
	// Never replace an existing certificate. A partial write is rejected by the
	// reader's exact length and digest checks (and removed on reported failure).
	FILE *out=std::fopen(destination.c_str(),"wbx");if(!out)return false;
	const bool wrote=std::fwrite(b.data(),1,b.size(),out)==b.size();
	const bool closed=std::fclose(out)==0;
	if(!wrote || !closed)std::remove(destination.c_str());
	return wrote && closed;
}

enum class Status { LegacyUncertified, Invalid, Resident };

inline const char *statusName(Status s)
{
	switch(s){case Status::LegacyUncertified:return "legacy_uncertified";
		case Status::Invalid:return "invalid_resident_evidence";
		case Status::Resident:return "resident";}
	return "invalid_resident_evidence";
}

inline Status restore(const std::string &path,const std::vector<uint8_t> &packet,RemasterFrame &frame)
{
	frame.spriteObstacleSupport.reset();
	FILE *file=std::fopen((path+suffix).c_str(),"rb");
	if(!file)return errno==ENOENT?Status::LegacyUncertified:Status::Invalid;
	std::vector<uint8_t> b(maxBytes+1);
	const size_t size=std::fread(b.data(),1,b.size(),file);
	const bool read=!std::ferror(file);std::fclose(file);
	if(!read || size<8+5*8 || size>maxBytes)return Status::Invalid;
	const bool datumVersion=!std::memcmp(b.data(),datumMagic,8);
	if(!datumVersion && std::memcmp(b.data(),magic,8))return Status::Invalid;
	b.resize(size);
	Reader in(b);in.offset=size-8;uint64_t checksum;
	if(!in.ReadU64(checksum) || checksum!=S9xRemasterSpriteSupportDigest(b.data(),size-8))return Status::Invalid;
	b.resize(size-8);in.offset=8;
	uint64_t length,digest;
	auto s=std::make_shared<RemasterSpriteObstacleSupport>(); auto &c=s->context;
	if(!in.ReadU64(length) || length!=packet.size() || !in.ReadU64(digest) ||
		digest!=S9xRemasterSpriteSupportDigest(packet.data(),packet.size()) ||
		!in.ReadU64(s->restoredProfilePin) || !s->restoredProfilePin || !in.ReadU64(c.romIdentity))return Status::Invalid;
	for(uint16_t *v:{&c.roomIndex,&c.previousRoomIndex,&c.backgroundScrollX,&c.backgroundScrollY,&c.actorScrollX,&c.actorScrollY})
		if(!in.ReadU16(*v))return Status::Invalid;
	for(uint8_t *v:{&c.module,&c.submodule,&c.constructionPhase,&c.savedModule,&c.roomTransitionFlags,&c.collisionMode})
		if(!in.ReadU8(*v))return Status::Invalid;
	uint8_t flags;
	if(!scope(frame,c) || !in.ReadU8(flags) || flags>3)return Status::Invalid;
	c.verifiedAlttpRom=c.indoors=true;c.hasTerrainActors=flags&1;c.hasObstacleActors=flags&2;
	for(auto &a:c.obstacleActors) {
		if(!in.ReadU16(a.x) || !in.ReadU16(a.y))return Status::Invalid;
		for(uint8_t *v:{&a.type,&a.state,&a.z,&a.plane,&a.xSubpixel,&a.xVelocity,&a.yVelocity})
			if(!in.ReadU8(*v))return Status::Invalid;
		if(!in.ReadU8(flags) || flags>1)return Status::Invalid;
		a.hasMotion=flags;
	}
	for(auto &o:c.terrainOam)
		if(!in.ReadU16(o.x) || o.x>=512 || !in.ReadU8(o.y) || !in.ReadU8(o.name) || !in.ReadU8(o.flags) ||
			!in.ReadU8(o.size) || (o.size!=0 && o.size!=2))return Status::Invalid;
	auto i32=[&](int32_t &v){uint32_t bits;if(!in.ReadU32(bits))return false;
		v=bits<=INT32_MAX?int32_t(bits):int32_t(int64_t(bits)-INT64_C(4294967296));return true;};
	s->residentDatums=std::make_unique<RemasterDungeonActorDatums>();
	for(auto *d:{&s->residentDatums->floor,&s->residentDatums->threshold})for(auto &plane:*d)for(auto &v:plane) {
		if(!i32(v.base) || !i32(v.owner) || !in.ReadU8(flags) ||
			flags>uint8_t(datumVersion?RemasterDungeonDatumStatus::UnresolvedRoomDatum:RemasterDungeonDatumStatus::NonGeometric))return Status::Invalid;
		v.status=RemasterDungeonDatumStatus(flags);
		if((v.status==RemasterDungeonDatumStatus::Solved)!=(v.base!=255))return Status::Invalid;
	}
	for(auto &v:s->liveAttributes)if(!in.ReadU8(v))return Status::Invalid;
	s->liveAttributesAvailable=true;
	for(size_t i=0;i<s->cells.size();i++) {
		auto &v=s->cells[i];const auto &d=s->residentDatums->floor[i/4096][i%4096];const auto attr=s->liveAttributes[i];
		if(!i32(v.component) || !i32(v.base) || !i32(v.planeBase) || !in.ReadU8(flags) || flags>15)return Status::Invalid;
		v.observed=flags&1;v.wall=flags&2;v.conflict=flags&4;v.semanticFloorSupport=flags&8;
		const int contact=d.status==RemasterDungeonDatumStatus::Solved && (attr==0 || attr==0x22)?d.base:255;
		if(v.base!=d.base || v.planeBase!=contact || v.observed!=(contact!=255) ||
			v.conflict!=(d.status==RemasterDungeonDatumStatus::Conflict))return Status::Invalid;
	}
	uint16_t count;if(!in.ReadU16(count) || count>512 || (count && !(c.hasTerrainActors && c.hasObstacleActors)))return Status::Invalid;
	std::set<std::tuple<int,int,int>> seen;
	for(size_t i=0;i<count;++i) {
		RemasterSpriteObstacleSupport::HiddenChild h{};uint8_t slot;
		if(!i32(h.x) || h.x<-256 || h.x>263 || !i32(h.y) || h.y<-32768 || h.y>32791 ||
			!in.ReadU8(slot) || slot>=128 || c.terrainOam[slot].size!=2 || !in.ReadTileId(h.id) ||
			!ValidTileId(h.id) || h.id.bitDepth!=4 || !in.ReadU8(flags) || flags>3 ||
			(h.x+8>0 && h.y+8>0 && h.x<int(frame.width) && h.y<int(frame.height)) ||
			!seen.emplace(slot,h.x,h.y).second)return Status::Invalid;
		h.slot=slot;h.h=flags&1;h.v=flags&2;s->hiddenChildren.push_back(h);
	}
	if(in.offset!=b.size())return Status::Invalid;
	frame.spriteObstacleSupport=std::move(s);
	return Status::Resident;
}
} // namespace RemasterSpriteSupportPacket
#endif
