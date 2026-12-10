#ifndef S9X_REMASTER_DUNGEON_WALL_BAND_H
#define S9X_REMASTER_DUNGEON_WALL_BAND_H

// Complete classified assemblies, not camera exposure or hash-wide roles.
// This header consumes Placement read-only and never writes physical support.
#include "frame.h"
#include "dungeon_visible_face.h"

namespace S9xRemasterVisibleFace {
struct WallBand {
	uint8_t downhill=0;
	uint64_t mask=0;
	int assembly=0, direction=-1, phase=0;
	bool corner=false, frame=false;
};
// Stored positive-axis perimeter faces end in trim. Reverse templates start
// in trim and already encode the intrinsic flip of their three face words;
// only the additional footprint transform reverses their displayed facing.
inline int sectionDown(int axis,int reverse,int flip) {
	return (reverse?-1:1)*((flip&(axis?1:2))?-1:1);
}
inline bool phasedWall(const RemasterDungeonFloorContext::Placement &t) {
	// Preserve authored corner bands already carrying a complete positive
	// eight-level tier. Those use legacy edge equations at their interfaces.
	const int low=*std::min_element(t.height.begin(),t.height.end());
	return low>=8 && low%8==0 && *std::max_element(t.height.begin(),t.height.end())<=low+7;
}
inline WallBand wallBand(const RemasterDungeonFloorContext::Placement &t,
	int cell,int axis,int down,bool section,bool tileOffsets=false) {
	using Surface=RemasterDungeonFloorContext::Surface;
	WallBand out;
	if(!t.hasHeight || t.stairSourceAmbiguous || t.authoredObstacle || t.obstacleAssembly || t.diagonalHeightPreview)return out;
	static const int dx[]={0,0,-1,1},dy[]={-1,1,0,0};
	if(section)out.downhill=axis?(down>0?8:4):(down>0?2:1);
	const int source=t.wallTemplateOffset;
	const bool perimeter=source==0x2c8 || source==0x2d8 || source==0x2e8 || source==0x2f8 ||
		source==0x308 || source==0x318 || source==0x328 || source==0x338;
	out.corner=t.surface==Surface::Wall && source>=0xb66 && source<=0xd46;
	out.frame=(t.surface==Surface::Door || (t.surface==Surface::ClosedDoor && t.closedDoorAssembly)) &&
		t.doorAssembly && t.doorTemplateOffset && t.doorDirection<4;
	if(!section && !(t.surface==Surface::Wall && perimeter) && !out.corner && !out.frame)return {};
	out.mask=out.frame && !t.closedDoorAssembly?(t.hasDoorframeMask?t.doorframeMask:0):UINT64_MAX;
	if(!out.mask)return {};
	Region r{t.height,t.hflip,t.vflip,true};
	if(!out.downhill && !out.frame) {
		if(tileOffsets && perimeter) {
			const int offset=(source-0x2c8)/0x10%4;
			const int axis=offset<2,reverse=offset&1;
			// The classifier identifies the ROM template (including its
			// intrinsic face flip). Undo that native bit before applying the
			// placement transform. The other flip is tangent to this face.
			const int down=sectionDown(axis,reverse,(t.hflip | t.vflip<<1)^(reverse<<(axis?0:1)));
			out.downhill=axis?(down>0?8:4):(down>0?2:1);
		} else if(tileOffsets && out.corner) {
			// Signed half-tile trend, not an exact ramp test. Local jagged
			// relief is retained; the recognized ROM corner supplies provenance.
			int tx=0,ty=0;
			for(int y=0;y<8;y++)for(int x=0;x<8;x++) {
				const int h=sample(r,x,y);tx+=(x<4?-h:h);ty+=(y<4?-h:h);
			}
			out.downhill=(tx>0?4:tx<0?8:0)|(ty>0?1:ty<0?2:0);
		} else {
			// Monotone authored relief supplies one or two explicit facings. Flat
			// perimeter caps use the exact handler direction, never default normals.
			for(int axis=0;axis<2;axis++) {
				int sign=0;bool good=true;
				for(int y=0;y<8;y++)for(int x=0;x<8;x++)if((axis?x:y)<7) {
					int d=sample(r,x+(axis?1:0),y+(axis?0:1))-sample(r,x,y);
					if(d && sign && (d>0?1:-1)!=sign)good=false;
					if(d)sign=d>0?1:-1;
				}
				if(good && sign)out.downhill|=axis?(sign>0?4:8):(sign>0?1:2);
			}
			if(!out.downhill && perimeter) {
				int d=source==0x2c8 || source==0x308?3:source==0x2d8 || source==0x318?2:
					source==0x2e8 || source==0x328?1:0;
				int x=dx[d]*(t.hflip?-1:1),y=dy[d]*(t.vflip?-1:1);
				for(int k=0;k<4;k++)if(dx[k]==x && dy[k]==y)out.downhill=1<<k;
			}
		}
		if(!out.corner && (out.downhill&(out.downhill-1)))return {};
		// A folded corner has two facings; its surviving straight branches
		// legitimately have only one. Both are independently classified ROM
		// members. No signed orientation leaves the facing unproved.
		if(out.corner && !out.downhill)return {};
	}
	if(out.frame) {
		out.assembly=t.doorAssembly;out.direction=t.doorDirection;
		// Direction is room-facing/downhill. ROM origin defines each band even
		// when its pixels form disconnected jambs around an open void.
		int d=t.doorDirection^1;out.downhill=1<<d;
		int origin=t.doorAssembly-1;
		int band=t.doorDirection==0?origin/64+2-cell/64:t.doorDirection==1?cell/64-origin/64:
			t.doorDirection==2?origin%64+2-cell%64:cell%64-origin%64;
		if(band<0 || band>2)return {};
		int maximum=INT16_MIN;
		for(int k=0;k<64;k++)if(out.mask&(UINT64_C(1)<<k))maximum=std::max(maximum,int(t.height[k]));
		int block=maximum>=0?maximum/8*8:0;bool phased=block>0 && block==8*band;
		for(int k=0;k<64;k++)if(out.mask&(UINT64_C(1)<<k))phased&=
			(!t.closedDoorAssembly && t.height[k]==0) || (t.height[k]>=block && t.height[k]<=block+7);
		if(phased && !t.closedDoorAssembly)for(int k=0;k<64;k++)if(!t.height[k])out.mask&=~(UINT64_C(1)<<k);
		out.phase=8*band-(phased?block:0);
	}
	return out;
}
inline uint8_t wallEdgeSamples(const WallBand &a,const Region &ar,const WallBand &b,const Region &br,int dx,int dy) {
	uint8_t mask=0;
	for(int k=0;k<8;k++) {
		int ax=dx?(dx>0?7:0):k,ay=dy?(dy>0?7:0):k,bx=dx?(dx>0?0:7):k,by=dy?(dy>0?0:7):k;
		int ak=(ar.vflip?7-ay:ay)*8+(ar.hflip?7-ax:ax),bk=(br.vflip?7-by:by)*8+(br.hflip?7-bx:bx);
		if((a.mask&(UINT64_C(1)<<ak)) && (b.mask&(UINT64_C(1)<<bk)))mask|=1<<k;
	}
	return mask;
}
// An interior folded member can join two separately supported runs if both
// inward arms survive in their ordered three-word strips. Check the final
// words and classified provenance on this BG, not the entire 4x4, whose
// unused rows/columns may be overwritten. Return only the two signed arm
// directions, never a support owner or a geometry replacement.
inline uint8_t tileFoldIncoming(const RemasterDungeonFloorContext::Placement *tiles,
	const uint16_t *words,const uint8_t *rom,int cell,uint8_t facing) {
	using Surface=RemasterDungeonFloorContext::Surface;
	const int off=tiles[cell].wallTemplateOffset;
	if(off<0xb66 || off>0xd46 || (off-0xb66)%0x20 || !(facing&3) || !(facing&12))return 0;
	static constexpr int dx[]={0,0,-1,1},dy[]={-1,1,0,0};
	uint8_t result=0;
	for(int x=0;x<4;x++)for(int y=0;y<4;y++) {
		const int ox=cell%64-x,oy=cell/64-y;
		if(ox<0 || ox>60 || oy<0 || oy>60)continue;
		auto match=[&](int xx,int yy) {
			const int i=(oy+yy)*64+ox+xx,k=off+2*(xx*4+yy);
			const auto &t=tiles[i];
			return words[i]==(rom[k]|rom[k+1]<<8) && t.wallTemplateOffset==off && t.surface==Surface::Wall &&
				t.hasHeight && !t.stairSourceAmbiguous && !t.diagonalHeightPreview && !t.authoredObstacle && !t.obstacleAssembly;
		};
		if(!match(x,y))continue;
		uint8_t arms=0;
		for(int d=0;d<4;d++) {
			const int xx=x-dx[d],yy=y-dy[d];
			if(xx<0 || xx>=4 || yy<0 || yy>=4 || !match(xx,yy))continue;
			const int neighbor=(oy+yy)*64+ox+xx;
			const auto arm=wallBand(tiles[neighbor],neighbor,-1,0,false,true).downhill;
			if(arm!=(facing&(dx[d]?12:3)))continue;
			for(int start=0;start<=1;start++) {
				const bool strip=dx[d]?(x>=start && x<start+3 && xx>=start && xx<start+3 &&
					match(start,y) && match(start+1,y) && match(start+2,y)):
					(y>=start && y<start+3 && yy>=start && yy<start+3 &&
					match(x,start) && match(x,start+1) && match(x,start+2));
				if(strip)arms|=1<<d;
			}
		}
		if((arms&3) && (arms&12)) {
			if(result)return 0; // same placed fold cannot select between two origins
			result=arms;
		}
	}
	return result;
}
inline uint8_t cornerFaceSamples(const Region &a,const Region &b,int dx,int dy,uint8_t mask) {
	int am=*std::max_element(a.height.begin(),a.height.end()),bm=*std::max_element(b.height.begin(),b.height.end());
	for(int k=0;k<8;k++) {
		int ax=dx?(dx>0?7:0):k,ay=dy?(dy>0?7:0):k,bx=dx?(dx>0?0:7):k,by=dy?(dy>0?0:7):k;
		if((am<bm && sample(a,ax,ay)==am) || (bm<am && sample(b,bx,by)==bm))mask&=~(1<<k);
	}
	return mask;
}
// A LOW outer-corner writer places an ordered 4x4 in both BGs. Only a
// complete, uniquely matched footprint on THIS BG may authorize the two
// internal folds below. A surviving strip, peeled peer BG, or equal corner
// family is not that proof. Returns screen-space masks for two *incoming*
// unit faces, not a mask of the tile's authored relief for publication.
inline std::array<uint8_t,4> lowOuterFoldIncoming(const RemasterDungeonFloorContext::Placement *tiles,
	const uint16_t *words,const uint8_t *rom,int cell) {
	using Surface=RemasterDungeonFloorContext::Surface;
	const auto &t=tiles[cell];
	const int source=t.wallTemplateOffset;
	if(source<0xbe6 || source>0xc46 || (source-0xbe6)%0x20 || t.surface!=Surface::Wall ||
		!t.hasHeight || t.stairSourceAmbiguous || t.authoredObstacle || t.obstacleAssembly || t.diagonalHeightPreview)return {};
	const int lo=*std::min_element(t.height.begin(),t.height.end());
	for(int y=0;y<8;y++)for(int x=0;x<8;x++)if(t.height[y*8+x]!=lo+7-std::min(x,y))return {};
	const int dx=t.hflip?-1:1,dy=t.vflip?-1:1, cx=cell%64,cy=cell/64;
	int matches=0;bool internal=false;
	// Check all exact LOW outer-corner family occurrences containing this
	// cell, not just the classifier's winning strip. Priority is also exact.
	for(int off=0xbe6;off<=0xc46;off+=0x20)for(int x=0;x<4;x++)for(int y=0;y<4;y++) {
		const int k=off+2*(x*4+y);
		if(words[cell]!=(rom[k]|rom[k+1]<<8))continue;
		const int ox=cx-x,oy=cy-y;
		if(ox<0 || ox>60 || oy<0 || oy>60)continue;
		bool exact=true;
		for(int xx=0;exact&&xx<4;xx++)for(int yy=0;yy<4;yy++) {
			const int at=off+2*(xx*4+yy);
			if(words[(oy+yy)*64+ox+xx]!=(rom[at]|rom[at+1]<<8)){exact=false;break;}
		}
		if(!exact)continue;
		if(++matches>1)return {};
		internal=off==source && x-dx>=0 && x-dx<4 && y-dy>=0 && y-dy<4;
	}
	if(!internal)return {};
	// Both upstream members must be the authored straight unit ramps of the
	// footprint. This validates them before any neighbor votes on a datum.
	for(int axis=0;axis<2;axis++) {
		const auto &n=tiles[cell-(axis?dy*64:dx)];
		if(n.surface!=Surface::Wall || n.wallTemplateOffset!=source || !n.hasHeight || n.stairSourceAmbiguous ||
			n.authoredObstacle || n.obstacleAssembly || n.diagonalHeightPreview)return {};
		Region nr{n.height,n.hflip,n.vflip,true};
		const int base=*std::min_element(n.height.begin(),n.height.end());
		for(int y=0;y<8;y++)for(int x=0;x<8;x++) {
			const int q=axis?(dy>0?y:7-y):(dx>0?x:7-x);
			if(sample(nr,x,y)!=base+7-q)return {};
		}
	}
	std::array<uint8_t,4> masks={};
	// The perpendicular crest is flat in the inward direction and does not
	// belong to this unit face. Room-space indexing reverses with the other
	// flip. Never select a subset by testing whether its heights agree.
	masks[dy>0?1:0]=0xff^(1<<(dx>0?0:7));
	masks[dx>0?3:2]=0xff^(1<<(dy>0?0:7));
	return masks;
}
// A HIGH-corner outer band can be a unit face clipped by a ceiling. This
// proves the region geometrically, before examining the proposed tangent
// neighbor (in particular, not by selecting whichever deltas happen to agree).
// Require the ordered downhill branch as independent assembly evidence.
inline uint64_t highCornerFaceMask(const RemasterDungeonFloorContext::Placement *tiles,
	int cell,int dir) {
	const auto high=[](int s){return (s>=0xb66 && s<=0xbc6 && (s-0xb66)%0x20==0) ||
		(s>=0xc66 && s<=0xcc6 && (s-0xc66)%0x20==0);};
	const auto &t=tiles[cell];
	if(!high(t.wallTemplateOffset) || !t.hasHeight || t.stairSourceAmbiguous)return UINT64_MAX;
	Region r{t.height,t.hflip,t.vflip,true};
	const int lo=*std::min_element(t.height.begin(),t.height.end()),hi=*std::max_element(t.height.begin(),t.height.end());
	if(hi<=lo || hi>=lo+7)return UINT64_MAX;
	static const int dx[]={0,0,-1,1},dy[]={-1,1,0,0};
	uint64_t face=0;
	for(int y=0;y<8;y++)for(int x=0;x<8;x++) {
		const int q=dir==0?y:dir==1?7-y:dir==2?x:7-x;
		if(sample(r,x,y)!=std::min(hi,lo+q))return UINT64_MAX;
		if(lo+q<hi)face|=UINT64_C(1)<<((t.vflip?7-y:y)*8+(t.hflip?7-x:x));
	}
	const int x=cell%64+dx[dir],y=cell/64+dy[dir];
	if(x<0 || x>=64 || y<0 || y>=64)return UINT64_MAX;
	const auto &n=tiles[y*64+x];
	if(!high(n.wallTemplateOffset) || (t.wallTemplateOffset-0xb66)/0x40!=(n.wallTemplateOffset-0xb66)/0x40 ||
		!n.hasHeight || n.stairSourceAmbiguous || n.surface!=RemasterDungeonFloorContext::Surface::Wall)return UINT64_MAX;
	Region nr{n.height,n.hflip,n.vflip,true};int delta=INT_MIN;
	for(int k=0;k<8;k++) {
		int ax=dx[dir]?(dx[dir]>0?7:0):k,ay=dy[dir]?(dy[dir]>0?7:0):k;
		int bx=dx[dir]?7-ax:ax,by=dy[dir]?7-ay:ay;
		// The downstream member must itself be an exact unit continuation.
		if(sample(nr,bx+dx[dir],by+dy[dir])-sample(nr,bx,by)!=-1)return UINT64_MAX;
		int d=sample(r,ax,ay)-1-sample(nr,bx,by);
		if(delta!=INT_MIN && delta!=d)return UINT64_MAX;delta=d;
	}
	return face;
}
}
#endif
