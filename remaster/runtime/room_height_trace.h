#ifndef S9X_REMASTER_ROOM_HEIGHT_TRACE_H
#define S9X_REMASTER_ROOM_HEIGHT_TRACE_H

#include <array>
#include <climits>
#include <cstdint>
#include <ostream>
#include <vector>

// One producer-owned recording; never retained by a geometry cache. Positions
// are BG index * 4096 + cell. Collision planes are separate from BG indices.
namespace RemasterRoomHeightTrace {
enum Kind {
	Stage, MovementSeed, ReachSupport, StructuralSeam, Constraint, PhysicalRoot,
	PhysicalVisit, PhysicalCycle, PhysicalDatum, PhysicalResult, WallCandidate,
	WallSeam, WallAnchor, WallEquation, WallRoot, WallVisit, WallCycle,
	AnchorVote, WallResult, VisualResult, VisualPublish, SheetSeam, ShellContact,
	StructuralRejection, TerminalFold, WallExclusion, StructuralNode, WallOwnershipJoin
};
struct Event {
	Kind kind;
	int pass, from, to, value, extra;
	const char *reason; // static text only
	int owner;
};
struct Trace {
	struct VisualCell { int status=0, base=INT_MIN, component=-1; };
	uint16_t room=0xffff;
	int pass=0;
	bool truncated=false;
	std::vector<Event> events;
	std::vector<int> wallPositions;
	std::array<std::array<bool,8192>,2> publicationSeen{}; // seen / published
	std::array<VisualCell,8192> visual{};
	bool completeRoomProjection=false, wallsRan=false;
	void add(Kind kind,int from=-1,int to=-1,int value=0,int extra=0,const char *reason="",int owner=-1) {
		if(events.size()>=250000){truncated=true;return;}
		events.push_back({kind,pass,from,to,value,extra,reason,owner});
	}
	void stage(const char *name) { add(Stage,-1,-1,0,0,name); }
	int wall(int node) const { return node>=0 && node<int(wallPositions.size()) ? wallPositions[node] : -1; }
	void beginWalls() { ++pass;wallPositions.clear();stage("Visible walls: recognize face bands"); }
	void publication(int pos,bool published,int base,int status) {
		auto &seen=publicationSeen[published][pos];
		if(!seen){seen=true;add(VisualPublish,pos,-1,base,status,published?"Published to selected scene pixels":"Scene occurrence kept its existing base");}
	}
	void writeEvents(std::ostream &out) const {
		out<<"[";
		for(size_t i=0;i<events.size();++i) {
			const auto &e=events[i];if(i)out<<',';
			out<<'['<<e.kind<<','<<e.pass<<','<<e.from<<','<<e.to<<',';
			if(e.value==INT_MIN)out<<"null";else out<<e.value;
			out<<','<<e.extra<<",\""<<e.reason<<'"';
			if(e.owner>=0)out<<','<<e.owner;
			out<<']';
		}
		out<<']';
	}
};

inline Trace *&current() { static thread_local Trace *trace=nullptr;return trace; }
struct Scope {
	Trace *previous;
	explicit Scope(Trace *trace):previous(current()) { current()=trace; }
	~Scope() { current()=previous; }
};
}

#endif
