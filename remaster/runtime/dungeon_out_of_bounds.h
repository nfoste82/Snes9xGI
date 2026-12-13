#ifndef S9X_REMASTER_DUNGEON_OUT_OF_BOUNDS_H
#define S9X_REMASTER_DUNGEON_OUT_OF_BOUNDS_H

// One-way visual datum from both final structural maps. Neither viewport
// walls, local relief, nor sheet connectivity can vote on this datum.
namespace S9xRemasterVisibleFace {
struct RoomBoundaryDatum {
	RemasterVisualClaimStatus status=RemasterVisualClaimStatus::NotEvaluated;
	int base=0,wallBase=0,wall=-1,plane=-1;
	int sheets=0,walls=0;
};
inline RoomBoundaryDatum roomBoundaryDatum(uint16_t room,
	const RemasterDungeonFloorContext::Placement *const tiles[2],
	const RemasterDungeonHeightMap *const maps[2]) {
	using Surface=RemasterDungeonFloorContext::Surface;
	RoomBoundaryDatum result;
	const auto complete=[&](const RemasterDungeonHeightMap &m) {
		return m.roomIndex==room && m.hasRoomGeometry && m.hasPlaneOffsets && m.roomDiagnostics;
	};
	const bool bothComplete=complete(*maps[0]) && complete(*maps[1]);
	for(int bg=0;bg<2;bg++) {
		const auto &m=*maps[bg];
		for(int i=0;i<4096;i++) {
			const auto &t=tiles[bg][i];
			if(t.surface==Surface::OutOfBounds) {++result.sheets;continue;}
			const int base=m.offsets[i];
			if(!bothComplete || t.surface!=Surface::Wall || t.stairSourceAmbiguous || !t.tileHash ||
				m.producerHashes[i]!=t.tileHash || m.producerFlips[i]!=(t.hflip | (t.vflip<<1)) ||
				m.producerOwnedStair[i] || base==255 || base < -32767 || base > 32767)continue;
			for(int p=0;p<2;p++)if(!m.needsDoorPlacementDatum(p,i) && m.structuralPlaneOffsets[p][i]==base &&
				!m.roomDiagnostics->cells[p*4096+i].heightConflict) {
				++result.walls;
				if(result.wall<0 || result.wallBase<base) {
					result.wallBase=base;result.wall=bg*4096+i;result.plane=p;
				}
				break;
			}
		}
	}
	if(!result.sheets)return result;
	if(result.wall<0)result.status=RemasterVisualClaimStatus::Unanchored;
	// Check the signed frame datum's range, not the physical map's 255 sentinel.
	else if(result.wallBase>32767-8)result.status=RemasterVisualClaimStatus::Unsupported;
	else {result.base=result.wallBase+8;result.status=RemasterVisualClaimStatus::Solved;}
	return result;
}

// Connectivity is only a mesh domain. It does not infer ownership or alter
// the common room datum, even when nonflat sheets have unmatched edge relief.
template<class Join>
inline std::vector<int> roomBoundaryDomains(
	const RemasterDungeonFloorContext::Placement *const tiles[2],Join join) {
	using Surface=RemasterDungeonFloorContext::Surface;
	std::vector<int> out(8192,-1),pending;
	static constexpr int dx[]={0,0,-1,1},dy[]={-1,1,0,0};
	for(int bg=0;bg<2;bg++)for(int start=0;start<4096;start++) {
		const int root=bg*4096+start;
		if(tiles[bg][start].surface!=Surface::OutOfBounds || out[root]>=0)continue;
		out[root]=root;pending.clear();pending.push_back(root);
		for(size_t at=0;at<pending.size();at++) {
			const int a=pending[at]/4096,i=pending[at]%4096;
			for(int d=0;d<4;d++) {
				const int x=i%64+dx[d],y=i/64+dy[d];
				if(x<0 || x>=64 || y<0 || y>=64)continue;
				const int j=y*64+x;
				for(int b=0;b<2;b++)if(tiles[b][j].surface==Surface::OutOfBounds && join(a,i,b,j,d)) {
					const int next=b*4096+j;
					if(out[next]<0){out[next]=root;pending.push_back(next);}
				}
			}
		}
	}
	return out;
}
}
#endif
