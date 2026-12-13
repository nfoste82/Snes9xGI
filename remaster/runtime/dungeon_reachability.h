#ifndef REMASTER_DUNGEON_REACHABILITY_H
#define REMASTER_DUNGEON_REACHABILITY_H

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

// Completed USA room-loader inventory. WriteAttr2 addresses the contiguous
// attribute pair: bit $2000 in a byte-addressed door slot selects plane 1.
// This is not an artwork BG selector or Link's current plane.
struct RemasterDungeonIngress {
	bool available=false;
	std::array<uint8_t,104> slots{}; // $1980..$19df: type, address, direction; then four exit words
	bool hasToggleInventory=false;
	std::array<uint8_t,36> toggles{}; // $044e..$451 byte counts, then $06c0..$06df marker positions
	bool operator==(const RemasterDungeonIngress &b) const {
		return available==b.available && slots==b.slots && hasToggleInventory==b.hasToggleInventory && toggles==b.toggles;
	}
	template<class Mix> void mixInto(Mix mix) const {
		if(!available)return;
		mix(uint8_t(1));for(auto b:slots)mix(b);
		if(hasToggleInventory){mix(uint8_t(1));for(auto b:toggles)mix(b);}
	}
};

inline RemasterDungeonIngress S9xRemasterExtractDungeonIngress(const uint8_t *ram, size_t size, uint16_t room,
	bool completedDestination=false)
{
	RemasterDungeonIngress result;
	if(!ram || size<0x20000 || ram[0x10]!=7 || (!completedDestination && (ram[0x11] || ram[0xb0])) || !ram[0x1b] ||
		ram[0x46c] || (ram[0xa0]|ram[0xa1]<<8)!=room)return result;
	result.available=true;
	std::copy_n(ram+0x1980,96,result.slots.begin());
	std::copy_n(ram+0x19e2,8,result.slots.begin()+96);
	result.hasToggleInventory=true;
	std::copy_n(ram+0x44e,4,result.toggles.begin());
	std::copy_n(ram+0x6c0,32,result.toggles.begin()+4);
	// Loader resets counts, not the unused tail of each marker table.
	for(int k=0;k<2;k++) {
		const unsigned n=result.toggles[k*2]|result.toggles[k*2+1]<<8;
		if(n<=16 && !(n&1))std::fill_n(result.toggles.begin()+4+k*16+n,16-n,0);
	}
	return result;
}

// Additive owned sidecar, bound to the exact complete maps + attributes and
// room. This is an equality check against accidental sidecar mixups, not an
// authentication claim. ALTPIN2 has no standalone toggle records; packets
// with no sidecar have unknown inventory, not a certified zero-door room.
inline uint64_t S9xRemasterDungeonIngressInput(const uint8_t *maps,const uint8_t *attrs)
{
	uint64_t hash=UINT64_C(14695981039346656037);
	for(int i=0;i<16384;i++)hash=(hash^maps[i])*UINT64_C(1099511628211);
	for(int i=0;i<8192;i++)hash=(hash^attrs[i])*UINT64_C(1099511628211);
	return hash;
}

inline bool S9xRemasterReadDungeonIngress(const std::string &path,uint16_t room,const uint8_t *maps,
	const uint8_t *attrs,RemasterDungeonIngress &out)
{
	out={};
	std::array<uint8_t,158> data;
	std::ifstream f(path,std::ios::binary);
	if(!maps || !attrs || !f.read(reinterpret_cast<char *>(data.data()),122) || (data[8]|data[9]<<8)!=room)return false;
	const bool complete=!std::memcmp(data.data(),"ALTPIN3\0",8);
	if(complete) {if(!f.read(reinterpret_cast<char *>(data.data()+122),36))return false;}
	else if(std::memcmp(data.data(),"ALTPIN2\0",8))return false;
	if(f.peek()!=EOF)return false;
	uint64_t hash=0;for(int i=0;i<8;i++)hash|=uint64_t(data[10+i])<<(8*i);
	if(hash!=S9xRemasterDungeonIngressInput(maps,attrs))return false;
	out.available=true;std::copy_n(data.data()+18,out.slots.size(),out.slots.begin());
	out.hasToggleInventory=complete;if(complete)std::copy_n(data.data()+122,36,out.toggles.begin());
	return true;
}

enum class RemasterDungeonDoorSeedStatus : uint8_t {
	Admitted, Coalesced, InvalidRecord, AmbiguousDoor, UnknownPlane, UnsupportedLanding, BlockedLanding, SolverUnavailable
};
struct RemasterDungeonDoorSeed {
	// slot 0..15, exit 16..19, layer triggers 20..27, dungeon triggers 28..35.
	int record=-1,address=-1,direction=-1,type=-1,plane=-1,x=-1,y=-1,alias=-1;
	RemasterDungeonDoorSeedStatus status=RemasterDungeonDoorSeedStatus::InvalidRecord;
	bool operator==(const RemasterDungeonDoorSeed &b) const {
		return record==b.record && address==b.address && direction==b.direction && type==b.type &&
			plane==b.plane && x==b.x && y==b.y && alias==b.alias && status==b.status;
	}
	uint32_t node() const {return uint32_t((plane*488+y)*497+x);}
};
struct RemasterDungeonDoorSeeds {
	bool available=false, completeInventory=false, unmodeledTransition=false;
	std::vector<RemasterDungeonDoorSeed> records;
	bool operator==(const RemasterDungeonDoorSeeds &b) const {
		return available==b.available && completeInventory==b.completeInventory &&
			unmodeledTransition==b.unmodeledTransition && records==b.records;
	}
};

inline bool S9xRemasterDungeonDoorSeedEquivalent(const RemasterDungeonDoorSeeds &a,const RemasterDungeonDoorSeeds &b)
{
	// The resident map owns its original diagnostic history. Only geometry
	// inputs change the solve, not the wording/count of equivalent aliases.
	size_t j=0;
	for(const auto &entry:a.records)if(entry.status==RemasterDungeonDoorSeedStatus::Admitted) {
		while(j<b.records.size() && b.records[j].status!=RemasterDungeonDoorSeedStatus::Admitted)++j;
		if(j==b.records.size() || entry.node()!=b.records[j++].node())return false;
	}
	while(j<b.records.size() && b.records[j].status!=RemasterDungeonDoorSeedStatus::Admitted)++j;
	return j==b.records.size();
}

// USA $81:A81C..$81:AF8A cardinal dispatch coordinates. Exit and toggle
// tables omit direction; reverse the exact writer offsets, not a proximity
// search or a guess from collision art. XY here are room tile coordinates.
inline constexpr uint16_t S9xRemasterDungeonDoorOrigins[4][12]={
	{0x21c,0x23c,0x25c,0x39c,0x3bc,0x3dc,0x121c,0x123c,0x125c,0x139c,0x13bc,0x13dc},
	{0xd1c,0xd3c,0xd5c,0xb9c,0xbbc,0xbdc,0x1d1c,0x1d3c,0x1d5c,0x1b9c,0x1bbc,0x1bdc},
	{0x784,0xf84,0x1784,0x78a,0xf8a,0x178a,0x7c4,0xfc4,0x17c4,0x7ca,0xfca,0x17ca},
	{0x7b4,0xfb4,0x17b4,0x7ae,0xfae,0x17ae,0x7f4,0xff4,0x17f4,0x7ee,0xfee,0x17ee}
};

inline RemasterDungeonDoorSeeds S9xRemasterBuildDungeonDoorSeeds(const RemasterDungeonIngress &ingress,const uint8_t *attr)
{
	using Status=RemasterDungeonDoorSeedStatus;
	RemasterDungeonDoorSeeds out;
	if(!ingress.available || !attr)return out;
	out.available=true;out.completeInventory=ingress.hasToggleInventory;
	auto word=[](const auto &bytes,int i){return bytes[i]|bytes[i+1]<<8;};
	auto add=[&](int record,int address,int dir,int type) -> RemasterDungeonDoorSeed& {
		out.records.push_back({record,address,dir,type});return out.records.back();
	};
	for(int k=0;k<16;k++) {
		const int address=word(ingress.slots,32+2*k),typeSlot=word(ingress.slots,2*k),dir=word(ingress.slots,64+2*k);
		if(!address && !typeSlot && !dir)continue; // loader-cleared unused slots
		auto &s=add(k,address,dir,typeSlot&255);
		if(!address || (address&~0x3ffe) || dir>3 || (typeSlot>>8)!=k || (s.type&1) || s.type>=80)continue;
		s.plane=address>>13;s.status=Status::UnsupportedLanding;
	}
	for(auto &s:out.records)if(s.status!=Status::InvalidRecord)for(auto &p:out.records) {
		if(s.record!=p.record && p.status!=Status::InvalidRecord && s.address==p.address &&
			(s.direction!=p.direction || s.type!=p.type))s.status=p.status=Status::AmbiguousDoor;
	}
	auto match=[&](RemasterDungeonDoorSeed &s,bool anyPlane) {
		int found=-1;
		const int requestedPlane=s.plane;
		for(const auto &p:out.records) {
			if(p.record==s.record || p.status==Status::InvalidRecord || p.status==Status::UnknownPlane ||
				p.plane<0 || p.direction!=s.direction || (p.address&0x1ffe)!=(s.address&0x1ffe) ||
				(!anyPlane && requestedPlane!=p.plane))continue;
			const int canonical=p.alias>=0?p.alias:p.record;
			if(p.status==Status::AmbiguousDoor || (found>=0 && found!=canonical)){
				s.status=Status::AmbiguousDoor;s.plane=requestedPlane;return;
			}
			found=canonical;s.plane=p.plane;
		}
		if(found>=0){s.alias=found;s.status=Status::Coalesced;}
	};
	for(int k=0;k<4;k++) {
		const int address=word(ingress.slots,96+2*k);if(!address)continue;
		auto &s=add(16+k,address,-1,18);
		for(int d:{0,1})for(auto a:S9xRemasterDungeonDoorOrigins[d])if(a==address)s.direction=d;
		if(s.direction<0)continue;
		s.status=Status::UnsupportedLanding;
		match(s,true); // ExitToOw commonly decorates a real slot; use its plane and handler.
		if(s.alias<0 && s.status!=Status::AmbiguousDoor) {
			// An exit record by itself has no plane bit. Only a unique surviving
			// exact 8e entrance lane can supply that missing evidence.
			const int j=address/2+65;
			for(int p=0;p<2;p++)if(attr[p*4096+j]==0x8e && attr[p*4096+j+1]==0x8e &&
				attr[p*4096+j+64]==0x8e && attr[p*4096+j+65]==0x8e) {
				if(s.plane>=0){s.status=Status::AmbiguousDoor;s.plane=-1;break;}
				s.plane=p;
			}
			if(s.plane<0 && s.status!=Status::AmbiguousDoor)s.status=Status::UnknownPlane;
		}
	}
	if(ingress.hasToggleInventory)for(int kind=0;kind<2;kind++) {
		const int count=word(ingress.toggles,kind*2);
		if((count&1) || count>16) {add(20+8*kind,-1,-1,22-2*kind);out.completeInventory=false;continue;}
		for(int k=0;k<count/2;k++) {
			const int mark=word(ingress.toggles,4+16*kind+2*k);
			auto &s=add(20+8*kind+k,-1,-1,22-2*kind);
			out.unmodeledTransition=true;
			constexpr int displacement[]={-127,257,62,68};
			for(int d=0;d<4;d++)for(auto a:S9xRemasterDungeonDoorOrigins[d])if(a/2+displacement[d]==mark) {
				if(s.direction>=0)s.status=Status::AmbiguousDoor;
				s.address=a;s.direction=d;
			}
			if(s.direction<0 || s.status==Status::AmbiguousDoor || mark>=4031 || mark%64==63)continue;
			// The special writer chooses a target plane and ORs the marker into
			// the complete 2x2 lane. Never mistake isolated 95 art for a door.
			const int first=kind?0xa0:0x90;
			for(int p=0;p<2;p++) {
				const int marker=attr[p*4096+mark];
				bool exact=(marker&0xf0)==first && (marker&1)==(s.direction>=2);
				for(int off:{0,1,64,65}) {
					const int a=attr[p*4096+mark+off];
					exact &= a==marker;
				}
				if(exact){if(s.plane>=0){s.status=Status::AmbiguousDoor;s.plane=-1;}else s.plane=p;}
			}
			if(s.status==Status::AmbiguousDoor)continue;
			s.status=Status::UnsupportedLanding;
			match(s,s.plane<0); // closed/overwritten trigger may still have an exact owning ordinary slot
			if(s.alias<0 && s.plane<0 && s.status!=Status::AmbiguousDoor)s.status=Status::UnknownPlane;
		}
	}
	for(auto &s:out.records) {
		if(s.status!=Status::UnsupportedLanding)continue;
		const int t=s.type,d=s.direction,j=(s.address&0x1ffe)/2,x=j%64,y=j/64;
		// Large blast wall and north stair masks use a different interior
		// footprint. Preserve the actual record without inventing a body.
		if(t==48 || (t>=32 && t<=38)){out.unmodeledTransition=true;continue;}
		if(t==70 || t==8 || t==20 || t==22)out.unmodeledTransition=true;
		const auto &origins=S9xRemasterDungeonDoorOrigins[d];
		if(std::find(std::begin(origins),std::end(origins),s.address&0x1ffe)==std::end(origins))continue;
		// Full body immediately roomward of the furthest axial attribute
		// write, including the indexed closed footprint. No open-lane test,
		// no opening a private copy, and no search beyond this exact apron.
		const bool beta=t==2 || t==4 || t==8 || t==12 || t==16 || t>=64;
		int landingX=x+1,landingY=y;
		switch(d) {
		case 0: landingY=(y&32)+std::max(beta?10:7,y%32+3)-1;break;
		case 1: landingY=y-2;break;
		case 2: landingX=(x&32)+std::max(beta?8:5,x%32+3);break;
		case 3: landingX=x-2;break;
		}
		s.x=8*landingX;s.y=8*landingY;
		if(s.x<0 || s.x>496 || s.y<0 || s.y>487)continue;
		s.status=Status::Admitted;
		for(int yy=s.y/8+1;yy<=s.y/8+2;yy++)for(int xx=s.x/8;xx<=s.x/8+1;xx++)
			if(attr[s.plane*4096+yy*64+xx]!=0)s.status=Status::BlockedLanding;
	}
	// Retain every inventory record while avoiding duplicate movement starts.
	for(size_t i=0;i<out.records.size();i++) {
		auto &s=out.records[i];
		if(s.status==Status::Admitted)for(size_t j=0;j<i;j++) {
			const auto &p=out.records[j];
			if(p.status==Status::Admitted && s.node()==p.node()){s.status=Status::Coalesced;s.alias=p.record;break;}
		}
		if(s.alias>=0)for(const auto &p:out.records)if(p.record==s.alias) {
			s.x=p.x;s.y=p.y;s.plane=p.plane;if(p.alias>=0)s.alias=p.alias;
			// An exit/trigger alias does not certify an unresolved landing.
			// Retain the alias identity as well as the actual rejection reason.
			if(p.status!=Status::Admitted && p.status!=Status::Coalesced)s.status=p.status;
			break;
		}
	}
	return out;
}

inline void S9xRemasterWriteDungeonDoorSeeds(std::ostream &out,const RemasterDungeonDoorSeeds *proof)
{
	out<<"{\"available\":"<<(proof && proof->available?"true":"false")
		<<",\"completeInventory\":"<<(proof && proof->completeInventory?"true":"false")
		<<",\"unmodeledTransition\":"<<(proof && proof->unmodeledTransition?"true":"false")<<",\"records\":[";
	if(proof)for(size_t i=0;i<proof->records.size();i++) {
		if(i)out<<',';
		const auto &s=proof->records[i];
		static constexpr const char *names[]={"admitted","coalesced","invalid_record","ambiguous_door","unknown_plane","unsupported_landing","blocked_landing","solver_unavailable"};
		out<<"{\"record\":"<<s.record<<",\"address\":"<<s.address<<",\"direction\":"<<s.direction
			<<",\"type\":"<<s.type<<",\"plane\":"<<s.plane<<",\"landing\":["<<s.x<<','<<s.y
			<<"],\"alias\":"<<s.alias<<",\"status\":\""<<names[int(s.status)]<<"\"}";
	}
	out<<"]}";
}

struct RemasterDungeonReachability {
	// Positive evidence only: absent cells were not reached by this model.
	// Never equate that with game-wide impossibility (items, hops, warps, etc.).
	std::array<std::array<uint8_t,4096>,2> body{};
	std::array<uint32_t,2> positions{};
	unsigned doors=0, stairArcs=0, usedStairArcs=0;
	bool qualified=false; // complete supported *cardinal* inventory, not all game moves
	RemasterDungeonDoorSeeds doorSeeds;
	static constexpr uint32_t nodes=2*497*488;
	std::array<uint64_t,(nodes+63)/64> linkEquivalence{};
	bool equivalent(uint32_t n) const {
		return n<nodes && (linkEquivalence[n/64]&(UINT64_C(1)<<(n%64)));
	}
};

template<class Context>
inline std::shared_ptr<const RemasterDungeonReachability> S9xRemasterBuildDungeonReachability(const Context &c)
{
	if(!c.ingress.available || !c.collisionAttributes)return {};
	auto result=std::make_shared<RemasterDungeonReachability>();
	result->doorSeeds=S9xRemasterBuildDungeonDoorSeeds(c.ingress,c.collisionAttributes);
	result->qualified=result->doorSeeds.completeInventory && !result->doorSeeds.unmodeledTransition;
	std::vector<uint32_t> queue;
	auto visited=std::make_unique<std::array<uint8_t,2*497*488>>();
	auto in=[](int x,int y){return x>=0 && x<=496 && y>=0 && y<=487;};
	auto encode=[](int p,int x,int y){return uint32_t((p*488+y)*497+x);};
	auto push=[&](int p,int x,int y){
		if(!in(x,y))return;
		const auto n=encode(p,x,y);
		if(!(*visited)[n]){(*visited)[n]=1;queue.push_back(n);}
	};
	auto attr=[&](int p,int x,int y){return c.collisionAttributes[p*4096+(y/8)*64+x/8];};
	const int lx=c.linkX&511,ly=c.linkY&511,lp=c.linkPlane&1;
	bool legal=c.hasLinkMovementSeed && in(lx,ly);
	for(int y=(ly+8)/8;legal && y<=(ly+23)/8;y++)for(int x=lx/8;x<=(lx+15)/8;x++) {
		const int a=attr(lp,x*8,y*8);legal &= a==0 || (a>=0x80 && a<=0x8f);
	}
	if(legal)push(lp,lx,ly);else if(c.hasLinkMovementSeed)result->qualified=false;
	for(const auto &door:result->doorSeeds.records) {
		if(door.status==RemasterDungeonDoorSeedStatus::Admitted){push(door.plane,door.x,door.y);++result->doors;}
		else if(door.status!=RemasterDungeonDoorSeedStatus::Coalesced)result->qualified=false;
	}

	struct Arc {uint32_t from;uint8_t plane;uint16_t x,y;bool used=false;};
	std::vector<Arc> arcs;
	// The trigger is the first movement sample into the two-by-two stair
	// marker (Module07_08/10). Translate the reproduced aligned cardinal
	// approaches and arrivals relative to the marker, not arbitrary room
	// seeds. Unreproduced marker variants decline qualification.
	for(unsigned i=0;i<c.stairCount && i<c.stairs.size();i++) {
		const auto &s=c.stairs[i];
		if(s.x>60 || !s.y || s.y>59){result->qualified=false;continue;}
		const int x=s.x*8+8,y=s.y*8;
		const int marker=attr(0,x,y+8);
		if(marker!=0x1e && marker!=0x3e){result->qualified=false;continue;}
		bool matched=true;
		for(int p:{0,1})for(int yy:{y+8,y+16})for(int xx:{x,x+8})matched &= attr(p,xx,yy)==marker;
		if(!matched){result->qualified=false;continue;}
		const bool north=marker==0x1e;
		const int northPlane=north?0:1,southPlane=north?1:0;
		// Only the aligned approach is attested here. Destinations are full
		// legal bodies, not stair markers or seeds on the opposite plane.
		for(auto dir:{0,1}) {
			const int src=dir?southPlane:northPlane,dst=1-src;
			const int approach=dir?y+16:y-17,landing=dir?y-(north?24:27):y+(north?25:22);
			bool land=in(x,landing);
			for(int yy=(landing+8)/8;land && yy<=(landing+23)/8;yy++)for(int xx:{x,x+8})land &= attr(dst,xx,yy*8)==0;
			if(!land || !in(x,approach)){result->qualified=false;continue;}
			arcs.push_back({encode(src,x,approach),uint8_t(dst),uint16_t(x),uint16_t(landing)});
		}
	}
	result->stairArcs=unsigned(arcs.size());
	std::sort(arcs.begin(),arcs.end(),[](const Arc &a,const Arc &b){return a.from<b.from;});
	// An unrecognized stair marker is positive evidence of an incomplete
	// topology, not evidence of a disconnected usage.
	for(int i=0;i<8192 && result->qualified;i++) {
		const auto v=c.collisionAttributes[i];
		// Tile-trigger doors may not have an ordinary loader slot at all.
		// Their layer/dungeon toggles require independent ingress evidence.
		if(v>=0x90 && v<=0xaf){result->qualified=false;break;}
		if(v!=0x1d && v!=0x1e && v!=0x1f && v!=0x3d && v!=0x3e && v!=0x3f)continue;
		const int x=i%64,y=(i%4096)/64;
		bool known=false;
		for(unsigned j=0;j<c.stairCount && j<c.stairs.size();j++) {
			const auto &s=c.stairs[j];known |= x>=s.x+1 && x<=s.x+2 && y>=s.y+1 && y<=s.y+2;
		}
		if(!known)result->qualified=false;
	}
	static constexpr int dx[]={0,0,-1,1},dy[]={-1,1,0,0};
	static constexpr int ox[][3]={{0,8,15},{0,8,15},{0,0,0},{15,15,15}};
	static constexpr int oy[][3]={{8,8,8},{24,24,24},{8,16,23},{8,16,23}};
	auto step=[&](int p,int x,int y,int nx,int ny,int d) {
		const int center=attr(p,x+8,y+16);
		if(center>=0x80 && center<=0x8f && (center&1)!=(d>=2))return false;
		for(int k=0;k<3;k++) {
			const int a=attr(p,nx+ox[d][k],ny+oy[d][k]);
			if(a!=0 && !(a>=0x80 && a<=0x8f && (a&1)==(d>=2)))return false;
		}
		return true;
	};
	for(size_t q=0;q<queue.size();q++) {
		const uint32_t n=queue[q];const int x=n%497,row=n/497,y=row%488,p=row/488;
		++result->positions[p];
		for(int yy=(y+8)/8;yy<=(y+23)/8;yy++)for(int xx=x/8;xx<=(x+15)/8;xx++)
			if(c.collisionAttributes[p*4096+yy*64+xx]==0)result->body[p][yy*64+xx]=1;
		for(auto it=std::lower_bound(arcs.begin(),arcs.end(),n,[](const Arc &a,uint32_t at){return a.from<at;});it!=arcs.end() && it->from==n;++it) {
			if(!it->used){it->used=true;++result->usedStairArcs;}
			push(it->plane,it->x,it->y);
		}
		for(int d=0;d<4;d++) {
			const int nx=x+dx[d],ny=y+dy[d];
			if(in(nx,ny) && !(*visited)[encode(p,nx,ny)] && step(p,x,y,nx,ny,d))push(p,nx,ny);
		}
	}
	if(legal) {
		// A sufficient reuse certificate: same-plane mutual reachability in
		// the current collision graph. The preceding multi-source flood alone
		// cannot certify that Link (rather than a doorway) reached a node.
		// Reuse is safe for a *legal* seed that can return to Link and is also
		// in the independently certified first SCC of the original graph only
		// if we prove the forward route here as well. Flood forward from Link
		// then reverse within that set; no stair edges are needed for reuse.
		queue.clear();const auto first=encode(lp,lx,ly);(*visited)[first]=2;queue.push_back(first);
		for(size_t q=0;q<queue.size();q++) {
			const int x=queue[q]%497,y=queue[q]/497%488;
			for(int d=0;d<4;d++) {
				const int nx=x+dx[d],ny=y+dy[d];if(!in(nx,ny))continue;
				const auto n=encode(lp,nx,ny);
				if((*visited)[n]==1 && step(lp,x,y,nx,ny,d)){(*visited)[n]=2;queue.push_back(n);}
			}
		}
		queue.clear();(*visited)[first]=3;queue.push_back(first);
		for(size_t q=0;q<queue.size();q++) {
			const uint32_t n=queue[q];const int x=n%497,y=n/497%488;
			bool full=true;
			for(int yy=(y+8)/8;full && yy<=(y+23)/8;yy++)for(int xx=x/8;xx<=(x+15)/8;xx++) {
				const int a=attr(lp,xx*8,yy*8);full &= a==0 || (a>=0x80 && a<=0x8f);
			}
			if(full)result->linkEquivalence[n/64]|=UINT64_C(1)<<(n%64);
			for(int d=0;d<4;d++) {
				const int px=x-dx[d],py=y-dy[d];if(!in(px,py))continue;
				const auto prev=encode(lp,px,py);
				if((*visited)[prev]==2 && step(lp,px,py,x,y,d)){(*visited)[prev]=3;queue.push_back(prev);}
			}
		}
	}
	return result;
}
#endif
