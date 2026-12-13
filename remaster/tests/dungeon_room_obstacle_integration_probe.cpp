// Standalone failure-class probe; run directly, not a suite entry.
#include "../runtime/remaster.h"
#include <iostream>

int main()
{
	using C=RemasterDungeonFloorContext;
	auto words=std::make_unique<std::array<uint8_t,16384>>();
	auto gfx=std::make_unique<std::array<uint8_t,65536>>();
	auto attr=std::make_unique<std::array<uint8_t,8192>>();
	auto tiles=std::make_unique<std::array<C::Placement,4096>>();
	auto map=std::make_unique<RemasterDungeonHeightMap>();
	RemasterProfile profile;
	RemasterObstacleGroup group;group.name="original";
	for(int n=0;n<=3;n++) {
		uint8_t pixels[64];std::fill_n(pixels,64,n);
		for(int y=0;y<8;y++)for(int b=0;b<4;b++)(*gfx)[n*32+b/2*16+y*2+b%2]=(n&(1<<b))?255:0;
		const RemasterTileContentId id{S9xRemasterHashTile(4,pixels),1,4};
		auto &a=profile.assets[id];a.tileId=id;a.hasHeight=true;
		if(!n)a.tileRole=RemasterTileRole::Floor;
		else if(n<=2)for(int y=0;y<2;y++)group.members.push_back({id,n-1,y,0,false,bool(y),n==2});
	}
	C c;c.verifiedAlttpRom=c.indoors=true;c.roomIndex=7;c.linkX=80;c.linkY=64;
	c.constructedMaps=words->data();c.graphics=gfx->data();c.collisionAttributes=attr->data();c.placements=tiles->data();
	bool pass=true;
	const auto check=[&](bool ok,int flip,const char *what){if(!ok){pass=false;std::cerr<<"flip="<<flip<<": "<<what<<'\n';}};
	for(int flip=0;flip<4;flip++) {
		words->fill(0);attr->fill(1);
		for(int y=6;y<20;y++)for(int x=6;x<30;x++)(*attr)[y*64+x]=0;
		const auto index=[&](const auto &m){return (12+((flip&2)?-m.y:m.y))*64+16+((flip&1)?-m.x:m.x);};
		const auto write=[&](int i,int w){(*words)[2*i]=w;(*words)[2*i+1]=w>>8;};
		for(const auto &m:group.members) {
			const int i=index(m);write(i,(m.x+1)|((flip&1)?0x4000:0)|((m.vflip!=bool(flip&2))?0x8000:0));(*attr)[i]=1;
		}
		const auto solve=[&](const RemasterObstacleGroup &other){
			profile.obstacleGroups={group,other};S9xRemasterDungeonPlacements(c,profile,*tiles);
			return S9xRemasterBuildDungeonHeightMap(c,50,*map);
		};
		auto alias=group;alias.name="alias";
		// Different example origin, member order and canonical H orientation;
		// only the COMPLETE transformed physical claim is equivalent.
		for(auto &m:alias.members){m.x=2-m.x;m.hflip=!m.hflip;}
		std::reverse(alias.members.begin(),alias.members.end());
		check(solve(alias) && map->authoredObstacleCells==4 && map->solvedAuthoredObstacleCells==4 &&
			map->unmatchedAuthoredObstacleCells==0,flip,"equivalent examples must solve all four members");
		for(const auto &m:group.members) {
			const auto &t=(*tiles)[index(m)];
			check(t.tileHash==m.tileId.hash && t.hflip==bool(flip&1) && t.vflip==(m.vflip!=bool(flip&2)) && t.opaqueMask==UINT64_MAX,
				flip,"classified obstacle retains decoded identity, flips and opacity");
			check(t.hasHeight && t.height[0]==0 && map->offsets[index(m)]==0,flip,"valid authored zero relief and solved zero base");
		}
		for(int mode=0;mode<4;mode++) {
			auto different=alias;
			if(mode==0)different.members[0].z++;
			if(mode==1)different.members[0].supportContact=!different.members[0].supportContact;
			if(mode==2)different.movable=true;
			if(mode==3)different.members.pop_back();
			check(solve(different) && map->solvedAuthoredObstacleCells==0 && map->unmatchedAuthoredObstacleCells==4,
				flip,"non-equivalent complete overlap must remain ambiguous");
		}
		// A footprint whose contacts have no unique axis defaults south. Its
		// reversed example can match all cells and flips but point north.
		auto allContacts=group;allContacts.name="all_contacts";
		for(auto &m:allContacts.members)m.supportContact=true;
		auto reverseDirection=allContacts;reverseDirection.name="reverse_direction";
		for(auto &m:reverseDirection.members){m.y=-m.y;m.vflip=!m.vflip;}
		profile.obstacleGroups={allContacts,reverseDirection};S9xRemasterDungeonPlacements(c,profile,*tiles);
		check(S9xRemasterBuildDungeonHeightMap(c,50,*map) && map->unmatchedAuthoredObstacleCells==4 &&
			map->solvedAuthoredObstacleCells==0,flip,"opposed transformed support directions must remain ambiguous");
		const int edge=16+((flip&1)?-2:2);
		for(int y=10;y<=14;y++)(*attr)[y*64+edge]=1;
		check(solve(alias) && map->unmatchedAuthoredObstacleCells==0 && map->solvedAuthoredObstacleCells==0,flip,"deduplication cannot supply missing floor support");
		write(index(group.members.front()),3);
		check(solve(alias) && map->authoredObstacleCells==3 && map->unmatchedAuthoredObstacleCells==3 &&
			map->solvedAuthoredObstacleCells==0,flip,"overwritten footprint cannot claim surviving members");
	}
	if(pass)std::cout<<"PASS four transforms: equivalent claims, opacity, authored zero, Z/contact/movable/partial overlap, missing support and overwrite\n";
	return pass?0:1;
}
