#ifndef REMASTER_DUNGEON_REACHABILITY_H
#define REMASTER_DUNGEON_REACHABILITY_H

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

// USA Dungeon_LoadSingleDoorAttribute writes its cardinal ingress lanes to
// gameplay plane 0 (WriteAttr2), including doors with artwork drawn on BG1.
// Keep loader evidence, not a guess based on the camera, open pixels, or Link's
// current plane. An absent inventory is different from a room with zero doors.
struct RemasterDungeonIngress {
	bool available=false;
	std::array<uint8_t,104> slots{}; // $1980..$19df: type, address, direction; then four exit words
	bool operator==(const RemasterDungeonIngress &b) const {
		return available==b.available && slots==b.slots;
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
	return result;
}

// Additive owned sidecar, bound to the exact complete maps + attributes and
// room. This is an equality check against accidental sidecar mixups, not an
// authentication claim. Historic packets missing it retain legacy admission.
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
	std::array<uint8_t,122> data;
	std::ifstream f(path,std::ios::binary);
	if(!maps || !attrs || !f.read(reinterpret_cast<char *>(data.data()),data.size()) || f.peek()!=EOF ||
		std::memcmp(data.data(),"ALTPIN2\0",8) || (data[8]|data[9]<<8)!=room)return false;
	uint64_t hash=0;for(int i=0;i<8;i++)hash|=uint64_t(data[10+i])<<(8*i);
	if(hash!=S9xRemasterDungeonIngressInput(maps,attrs))return false;
	out.available=true;std::copy_n(data.data()+18,out.slots.size(),out.slots.begin());return true;
}

struct RemasterDungeonReachability {
	// Positive evidence only: absent cells were not reached by this model.
	// Never equate that with game-wide impossibility (items, hops, warps, etc.).
	std::array<std::array<uint8_t,4096>,2> body{};
	std::array<uint32_t,2> positions{};
	unsigned doors=0, stairArcs=0, usedStairArcs=0;
	bool qualified=false; // complete supported *cardinal* inventory, not all game moves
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
	result->qualified=true;
	auto opened=std::make_unique<std::array<uint8_t,8192>>();
	std::copy_n(c.collisionAttributes,8192,opened->begin());
	const auto &slots=c.ingress.slots;
	auto word=[&](int i){return slots[i]|slots[i+1]<<8;};
	std::vector<uint32_t> queue;
	auto visited=std::make_unique<std::array<uint8_t,2*497*488>>();
	auto in=[](int x,int y){return x>=0 && x<=496 && y>=0 && y<=487;};
	auto encode=[](int p,int x,int y){return uint32_t((p*488+y)*497+x);};
	auto push=[&](int p,int x,int y){
		if(!in(x,y))return;
		const auto n=encode(p,x,y);
		if(!(*visited)[n]){(*visited)[n]=1;queue.push_back(n);}
	};
	auto attr=[&](int p,int x,int y){return (*opened)[p*4096+(y/8)*64+x/8];};
	for(int k=0;k<20;k++) {
		const bool exit=k>=16;
		const int address=exit?word(96+2*(k-16)):word(32+2*k),type=exit?18:word(2*k)&0xfe;
		if(!address)continue;
		// ExitToOw is collected separately by the room loader; only its
		// north/south handlers emit addresses. In the initialized collision
		// table the exit must reproduce an axial doorway on gameplay plane 0.
		const int dir=exit?((address&0x0fff)>=0x800):word(64+2*k);
		// These slots describe other mechanisms, not cardinal apertures whose
		// open state is represented by the ordinary door attribute writer.
		if((address&~0x3ffe) || dir>3 || type>=80 || type==48 || type==70 ||
			(type>=32 && type<=38)){result->qualified=false;continue;}
		const int j=(address&0x1ffe)/2,x=j%64,y=j/64;
		const bool beta=type==2 || type==4 || type==8 || type==12 || type==16 || type>=64;
		const int lane=0x80+int(dir>=2);
		// A currently closed door has the same indexed two-by-two marker
		// that the native attribute producer wrote for this slot. Reproduce
		// the axial opened lanes only for that complete footprint; don't
		// replace arbitrary walls, peers' collision, or an overwritten door.
		bool closed=!exit && x<=61 && y<=60;
		for(int yy=1;closed && yy<=2;yy++)for(int xx=1;xx<=2;xx++)
			closed &= c.collisionAttributes[j+64*yy+xx]==0xf0+k;
		if(closed) {
			auto put=[&](int tx,int ty,int value){
				if(tx<0 || tx>=64 || ty<0 || ty>=64){result->qualified=false;return;}
				(*opened)[ty*64+tx]=value;
			};
			if(dir==0)for(int dy=0;dy<(beta?10:8);dy++)for(int dx:{1,2})
				put(x+dx,(y&32)+dy,!beta && dy==7?0:lane);
			if(dir==1)for(int dy=1;dy<=(beta?8:5);dy++)for(int dx:{1,2})put(x+dx,y+dy,lane);
			if(dir==2)for(int dy:{1,2})for(int dx=0;dx<(beta?8:6);dx++)put((x&32)+dx,y+dy,!beta && dx==5?0:lane);
			if(dir==3)for(int dy:{1,2})for(int dx=beta?1:0;dx<(beta?9:6);dx++)put(x+dx,y+dy,!beta && dx==0?0:lane);
		}
		const int sx=(dir==2?(x&32)+2:x+1)*8;
		const int sy=(dir==0?(y&32)+4:y)*8;
		bool legal=in(sx,sy),axial=false;
		for(int yy=sy+8;legal && yy<=sy+23;yy+=8)for(int xx:{sx,sx+8}) {
			const auto v=attr(0,xx,yy);
			const bool threshold=v>=0x80 && v<=0x8f && (v&1)==(dir>=2);
			legal &= v==0 || threshold;axial |= threshold;
		}
		if(!legal || !axial){result->qualified=false;continue;}
		push(0,sx,sy);++result->doors;
	}
	const int lx=c.linkX&511,ly=c.linkY&511,lp=c.linkPlane&1;
	bool legal=in(lx,ly);
	for(int y=(ly+8)/8;legal && y<=(ly+23)/8;y++)for(int x=lx/8;x<=(lx+15)/8;x++) {
		const int a=attr(lp,x*8,y*8);legal &= a==0 || (a>=0x80 && a<=0x8f);
	}
	if(legal)push(lp,lx,ly);else result->qualified=false;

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
		const auto v=(*opened)[i];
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
		// the actual opened graph. The preceding multi-source flood alone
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
