#ifndef S9X_REMASTER_DUNGEON_STATIC_WALL_ORDER_H
#define S9X_REMASTER_DUNGEON_STATIC_WALL_ORDER_H

// Included by dungeon_visible_face_runtime.h after the shared wall types and
// ordering predicate. Store only camera-independent equation inputs, never a
// winner or a frame-conditioned base. The unknown-order room solve is unchanged.
struct RemasterStaticWallOrderModel {
	struct Choice { RemasterVisibleWallCompetition test; int firstEdge,source; };
	using Overlay=std::unordered_map<int,RemasterVisibleFaceSolvedCell>; // BG*4096+cell
	// Hard limits on incremental work, independent of room size or visibility.
	// Oversized/dependent components keep both edges (unknown order).
	static constexpr size_t maxNodes=128,maxRelations=1024,maxTests=256,maxWork=2048;
	struct Group {
		std::vector<int> placements;
		std::vector<S9xRemasterVisibleFace::Region> regions;
		std::vector<S9xRemasterVisibleFace::Contact> contacts;
		std::vector<S9xRemasterVisibleFace::FloorContact> floors;
		std::vector<S9xRemasterVisibleFace::DatumContact> datums;
		std::vector<RemasterVisibleWallAnchor> anchors;
		std::vector<std::pair<int,int>> ownerUnions;
		std::vector<Choice> choices;
		size_t work()const {return regions.size()+contacts.size()+floors.size()+datums.size()+anchors.size()+ownerUnions.size();}
	};
	std::vector<Group> groups;

	template<class Root>
	void prepare(const RemasterDungeonFloorContext::Placement *const *tiles,
		const std::array<std::array<uint16_t,4096>,2> &words,const uint8_t *rom,
		const std::array<std::array<int,4096>,2> &nodes,
		const std::vector<S9xRemasterVisibleFace::WallBand> &bands,
		const std::vector<S9xRemasterVisibleFace::Region> &regions,
		const std::vector<S9xRemasterVisibleFace::Contact> &contacts,
		const std::vector<S9xRemasterVisibleFace::FloorContact> &floors,
		const std::vector<S9xRemasterVisibleFace::DatumContact> &datums,
		const std::vector<RemasterVisibleWallAnchor> &anchors,const std::vector<std::pair<int,int>> &unions,
		const std::vector<Choice> &choices,Root root,const std::vector<uint8_t> &tileFolds={}) {
		using Surface=RemasterDungeonFloorContext::Surface;
		std::vector<int> groupOfRoot(regions.size(),-1),local(regions.size(),-1);
		for(const auto &c:choices) {
			auto &i=groupOfRoot[root(c.source)];
			if(i<0){i=int(groups.size());groups.emplace_back();}
		}
		std::vector<bool> dependent(groups.size());
		std::vector<int> edgeIndex(contacts.size(),-1);
		auto groupFor=[&](int n){return groupOfRoot[root(n)];};
		// These terminal consumers are one-way, not owner-graph edges. Until
		// their own dependency closure can be updated, do not change a wall
		// component they may read (including an unanchored/conflicting crest).
		static constexpr int dx[]={0,0,-1,1},dy[]={-1,1,0,0};
		for(int bg=0;bg<2;bg++)for(int cell=0;cell<4096;cell++) {
			const int n=nodes[bg][cell];if(n<0)continue;
			const bool corner=bands[n].corner;
			const auto fold=corner?S9xRemasterVisibleFace::lowOuterFoldIncoming(tiles[bg],words[bg].data(),rom,cell):std::array<uint8_t,4>{};
			const bool tileFold=!tileFolds.empty() && tileFolds[n];
			const bool isFold=tileFold || std::any_of(fold.begin(),fold.end(),[](uint8_t mask){return mask;});
			const int g=groupFor(n);
			if(g>=0) {
				auto &group=groups[g];local[n]=int(group.regions.size());
				group.regions.push_back(regions[n]);group.placements.push_back(bg*4096+cell);
				// Frame masks have per-pixel physical attachments that the ordinary
				// wall publication overlay cannot rebase. Keep the whole group.
				dependent[g]=dependent[g] || isFold || bands[n].frame;
			}
			for(int d=0;d<4;d++) {
				const int x=cell%64-dx[d],y=cell/64-dy[d];
				if(x<0 || x>=64 || y<0 || y>=64)continue;
				const int j=y*64+x;
				if(g>=0 && (bands[n].downhill&(1<<d)) &&
					(tiles[0][j].surface==Surface::OutOfBounds || tiles[1][j].surface==Surface::OutOfBounds))dependent[g]=true;
				if((tileFold || fold[d]) && nodes[bg][j]>=0) {
					const int other=groupFor(nodes[bg][j]);if(other>=0)dependent[other]=true;
				}
			}
		}
		for(size_t i=0;i<contacts.size();i++) {
			auto e=contacts[i];const int g=groupFor(e.a);if(g<0)continue;
			auto &edges=groups[g].contacts;edgeIndex[i]=int(edges.size());
			e.a=local[e.a];e.b=local[e.b];edges.push_back(e);
		}
		for(auto f:floors) {const int g=groupFor(f.region);if(g>=0){f.region=local[f.region];groups[g].floors.push_back(f);}}
		for(auto e:datums) {const int g=groupFor(e.a);if(g>=0){e.a=local[e.a];e.b=local[e.b];groups[g].datums.push_back(e);}}
		for(auto a:anchors) {const int g=groupFor(a.node);if(g>=0){a.node=local[a.node];groups[g].anchors.push_back(a);}}
		for(auto e:unions) {const int g=groupFor(e.first);if(g>=0)groups[g].ownerUnions.emplace_back(local[e.first],local[e.second]);}
		for(auto c:choices) {
			const int g=groupFor(c.source);c.firstEdge=edgeIndex[c.firstEdge];groups[g].choices.push_back(c);
		}
		size_t out=0;
		for(size_t g=0;g<groups.size();g++) {
			auto &v=groups[g];if(dependent[g] || v.regions.size()>maxNodes || v.work()>maxRelations)continue;
			if(out!=g)groups[out]=std::move(v);++out;
		}
		groups.resize(out);
	}

	Overlay select(const RemasterFrame &f,const RemasterDungeonFloorContext &c,
		const RemasterVisibleFaceTemplateCache &faces,int8_t splitMain=-1,
		const RemasterDungeonFloorContext::Placement *current0=nullptr,
		const RemasterDungeonFloorContext::Placement *current1=nullptr)const {
		using namespace S9xRemasterVisibleFace;
		Overlay result;
		auto *trace=RemasterRoomHeightTrace::current();
		if(trace)trace->add(RemasterRoomHeightTrace::Stage,-1,-1,int(groups.size()),splitMain,
			"Static raster ordering: eligible groups and attested split main BG index");
		if(groups.empty() || f.scenePixels.empty() || !faces.solved || !faces.solved->valid)return result;
		const auto &base=*faces.solved;
		const RemasterDungeonFloorContext::Placement *tiles[]={current0?current0:base.placements[0].data(),
			current1?current1:base.placements[1].data()};
		size_t tests=maxTests,work=maxWork;
		for(const auto &g:groups) {
			if(g.choices.size()>tests || g.work()>work)break;
			tests-=g.choices.size();
			std::vector<bool> omitted;
			for(const auto &choice:g.choices) {
				const int front=S9xRemasterVisibleWallOrder(f,c,tiles,faces.words,choice.test,
					[&](const auto &p,const auto &i){return !i.hasPlacementHeight && !f.contextGeometry.count(p.instanceId);},splitMain);
				if(front<0)continue;
				if(omitted.empty())omitted.resize(g.contacts.size());
				omitted[choice.firstEdge+1-front]=true;
			}
			if(omitted.empty())continue;
			if(trace)trace->add(RemasterRoomHeightTrace::Stage,g.placements.front(),-1,
				int(std::count(omitted.begin(),omitted.end(),true)),int(g.regions.size()),
				"Static raster ordering: group solved with pruned edges and node count");
			work-=g.work();
			std::vector<Contact> contacts;contacts.reserve(g.contacts.size());
			std::vector<int> parent(g.regions.size());for(size_t i=0;i<parent.size();i++)parent[i]=int(i);
			auto root=[&](int n){while(parent[n]!=n)n=parent[n];return n;};
			auto join=[&](int a,int b){a=root(a);b=root(b);if(a!=b)parent[b]=a;};
			for(size_t i=0;i<g.contacts.size();i++)if(!omitted[i]) {
				const auto &e=g.contacts[i];contacts.push_back(e);join(e.a,e.b);
			}
			for(const auto &e:g.datums)join(e.a,e.b);
			for(const auto &e:g.ownerUnions)join(e.first,e.second);
			std::vector<int> owner(parent.size(),-1),plane(parent.size(),-1);
			std::vector<bool> conflict(parent.size());
			for(const auto &a:g.anchors) {
				const int r=root(a.node);
				if(owner[r]>=0 && (owner[r]!=a.owner || plane[r]!=a.plane))conflict[r]=true;
				else {owner[r]=a.owner;plane[r]=a.plane;}
			}
			// The complete-room trace refers to global node IDs, not these
			// invocation-local equation indices.
			const auto solution=solve(g.regions,contacts,g.floors,g.datums,false);
			const auto agreeing=S9xRemasterAgreeingWallAnchors(solution,g.anchors,root,[](size_t){return false;});
			for(size_t n=0;n<parent.size();n++) {
				const int p=g.placements[n],r=root(int(n));auto v=base.cells[p/4096][p%4096];
				v.status=(conflict[r] && !agreeing[r]) || solution.status[n]==Status::Conflict?RemasterVisualClaimStatus::Conflict:
					solution.status[n]==Status::Solved && owner[r]>=0?RemasterVisualClaimStatus::Solved:RemasterVisualClaimStatus::Unanchored;
				v.base=solution.base[n];
				// Stable occurrence/component IDs belong to the room model.
				// This overlay changes neither ownership nor the static cache.
				result.emplace(p,v);
			}
		}
		return result;
	}
};
#endif
