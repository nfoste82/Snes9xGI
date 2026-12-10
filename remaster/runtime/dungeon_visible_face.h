#ifndef S9X_REMASTER_DUNGEON_VISIBLE_FACE_H
#define S9X_REMASTER_DUNGEON_VISIBLE_FACE_H

// Signed equations for independently identified exposed face regions. This
// solver does not identify exposure, select a gameplay plane, inspect ROMs or
// alter physical support graphs. Callers must establish those facts first.
// In particular a coincident BG cell or a matching tile hash is not ownership.
#include <array>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <utility>
#include <vector>
#include "room_height_trace.h"

namespace S9xRemasterVisibleFace {

struct Region {
	std::array<int16_t,64> height = {};
	bool hflip = false, vflip = false;
	// False includes missing source and ambiguous/overwritten ownership.
	bool established = false;
};

// One demonstrated contact between two regions on the same exposed surface.
// dx/dy points from a to b, step is the signed displayed pixel step across the
// edge. A tangent seam uses 0; an ordinary full unit face uses +/-1.
struct Contact {
	int a, b, dx, dy, step;
	// Exact assembly caps may have a plateau at the seam. The producer must
	// prove their normal/band independently before disabling the unit check.
	bool checkSlope=true;
	uint8_t samples=255;
	// Explicit placement equation. INT_MIN selects the legacy pixel equation.
	int tileDelta=INT_MIN;
};
// Complete assembly datum relation, independent of connected pixel masks.
// delta is base(b)-base(a), including the signed intrinsic relief phase.
struct DatumContact { int a,b,delta; };

// Floor height is supplied by the independently solved occupied support and
// local artwork at the actual contact, not by Link's plane or a nearby floor.
struct FloorContact { int region, x, y, height; bool placementBase=false; };

enum class Status { Unanchored, Solved, Conflict };
struct Result { std::vector<int> base; std::vector<Status> status; std::vector<int> component; };
#ifdef REMASTER_WALL_BAND_DIAGNOSTICS
struct EquationTrace {
 std::vector<int> relative,datum;
 std::vector<bool> invalid,cycle,anchorConflict;
};
inline thread_local EquationTrace *equationTrace=nullptr;
#endif

inline int sample(const Region &r, int x, int y) {
	return r.height[(r.vflip ? 7-y : y)*8 + (r.hflip ? 7-x : x)];
}

// The caller's contact list must cover the whole region being claimed. A bad
// edge, owner, or competing floor anchor invalidates its entire component; no
// priority/max/nearest datum or automatic normalization is used. INT_MIN is
// unresolved and 255 remains reserved by the legacy placement representation.
inline Result solve(const std::vector<Region> &regions,
	const std::vector<Contact> &contacts, const std::vector<FloorContact> &floors,
	const std::vector<DatumContact> &datums={},bool traceRoom=true) {
	const int size = int(regions.size());
	using namespace RemasterRoomHeightTrace;
	auto *trace=traceRoom?current():nullptr;
	if(trace)trace->stage("Visible walls: validate seam equations");
	std::vector<std::vector<std::pair<int,int>>> graph(size);
	std::vector<bool> invalid(size, false);
	for(int i=0;i<size;i++) invalid[i]=!regions[i].established;
	for(const auto &c:contacts) {
		if(c.a<0 || c.a>=size || c.b<0 || c.b>=size) continue;
		const bool tile=c.tileDelta!=INT_MIN;
		bool good=c.a!=c.b && std::abs(c.dx)+std::abs(c.dy)==1 && c.samples &&
			(tile?(c.tileDelta==0 || c.tileDelta==8 || c.tileDelta==-8):std::abs(c.step)<=1);
		int delta=INT_MIN;
		if(good && tile)delta=c.tileDelta;
		if(good && !tile) for(int k=0;k<8;k++) {
			if(!(c.samples&(1<<k)))continue;
			int ax=c.dx?(c.dx>0?7:0):k, ay=c.dy?(c.dy>0?7:0):k;
			int bx=c.dx?(c.dx>0?0:7):k, by=c.dy?(c.dy>0?0:7):k;
			int ah=sample(regions[c.a],ax,ay), bh=sample(regions[c.b],bx,by);
			if(c.checkSlope && c.step && (ah-sample(regions[c.a],ax-c.dx,ay-c.dy)!=c.step ||
				sample(regions[c.b],bx+c.dx,by+c.dy)-bh!=c.step)) good=false;
			int d=ah+c.step-bh;
			if(delta!=INT_MIN && delta!=d)good=false;
			delta=d;
		}
		// Keep even a rejected edge in the component: failing one member must
		// not let the remainder be independently published as if intact.
		if(!good) {invalid[c.a]=true;invalid[c.b]=true;delta=0;}
		if(trace)trace->add(WallEquation,trace->wall(c.a),trace->wall(c.b),good?delta:INT_MIN,good,
			good?(tile?"Signed tile base delta":"Signed base delta"):"Invalid seam equation; component cannot publish");
		graph[c.a].push_back({c.b,delta});graph[c.b].push_back({c.a,-delta});
	}
	for(const auto &c:datums) {
		if(c.a<0 || c.a>=size || c.b<0 || c.b>=size)continue;
		graph[c.a].push_back({c.b,c.delta});graph[c.b].push_back({c.a,-c.delta});
		if(trace)trace->add(WallEquation,trace->wall(c.a),trace->wall(c.b),c.delta,1,"Assembly datum relation");
	}
	std::vector<std::vector<int>> anchor(size);
	for(const auto &f:floors) {
		if(f.region<0 || f.region>=size)continue;
		if(f.x<0 || f.x>7 || f.y<0 || f.y>7){invalid[f.region]=true;continue;}
		anchor[f.region].push_back(f.placementBase?f.height:f.height-sample(regions[f.region],f.x,f.y));
	}
	Result out{std::vector<int>(size,INT_MIN),std::vector<Status>(size,Status::Unanchored),std::vector<int>(size,-1)};
	std::vector<int> relative(size,INT_MIN);
#ifdef REMASTER_WALL_BAND_DIAGNOSTICS
	if(equationTrace){equationTrace->relative.assign(size,INT_MIN);equationTrace->datum.assign(size,INT_MIN);
	 equationTrace->invalid=invalid;equationTrace->cycle.assign(size,false);equationTrace->anchorConflict.assign(size,false);}
#endif
	if(trace)trace->stage("Visible walls: traverse components and compare anchors");
	for(int start=0;start<size;start++) if(relative[start]==INT_MIN) {
		std::vector<int> queue(1,start);relative[start]=0;bool bad=false;int datum=INT_MIN;
		if(trace)trace->add(WallRoot,trace->wall(start));
#ifdef REMASTER_WALL_BAND_DIAGNOSTICS
		bool cycle=false,anchorConflict=false;
#endif
		for(size_t at=0;at<queue.size();at++) {
			int n=queue[at];bad|=invalid[n];
			for(int base:anchor[n]) {int d=base-relative[n];
			if(trace)trace->add(AnchorVote,trace->wall(n),trace->wall(start),d,datum,
				datum==INT_MIN?"First floor datum":datum==d?"Floor datum agrees":"Competing floor datum");
			if(datum!=INT_MIN && datum!=d){bad=true;
#ifdef REMASTER_WALL_BAND_DIAGNOSTICS
			 anchorConflict=true;
#endif
			}datum=d;}
			for(auto edge:graph[n]) {
				int v=relative[n]+edge.second;
				if(relative[edge.first]==INT_MIN){relative[edge.first]=v;queue.push_back(edge.first);
					if(trace)trace->add(WallVisit,trace->wall(n),trace->wall(edge.first),v,edge.second);}
				else if(relative[edge.first]!=v){bad=true;
					if(trace)trace->add(WallCycle,trace->wall(n),trace->wall(edge.first),v,relative[edge.first],"Inconsistent cycle");
#ifdef REMASTER_WALL_BAND_DIAGNOSTICS
				 cycle=true;
#endif
				}
			}
		}
		if(datum!=INT_MIN)for(int n:queue) {
			int v=datum+relative[n];if(v < -32767 || v > 32767 || v==255)bad=true;
		}
		for(int n:queue) {
			out.component[n]=start;
#ifdef REMASTER_WALL_BAND_DIAGNOSTICS
			if(equationTrace){equationTrace->relative[n]=relative[n];equationTrace->datum[n]=datum;
			 equationTrace->cycle[n]=cycle;equationTrace->anchorConflict[n]=anchorConflict;}
#endif
			out.status[n]=bad?Status::Conflict:datum==INT_MIN?Status::Unanchored:Status::Solved;
			if(out.status[n]==Status::Solved)out.base[n]=datum+relative[n];
			if(trace)trace->add(WallResult,trace->wall(n),trace->wall(start),out.base[n],int(out.status[n]),
				bad?"Equation conflict":datum==INT_MIN?"No floor datum":"Equation solved");
		}
	}
	return out;
}
}
#endif
