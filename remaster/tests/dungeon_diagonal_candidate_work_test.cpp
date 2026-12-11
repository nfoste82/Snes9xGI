#define ALTTP_TEST_BUILD_WORK
#include "../runtime/remaster.h"
#include "dungeon_geometry_cache_inventory.h"
#include <iostream>
#include <stdexcept>

static void require(bool pass,const char *why) { if(!pass)throw std::runtime_error(why); }

int main() try {
	using C=RemasterDungeonFloorContext;
	auto c=std::make_unique<C>();
	auto maps=std::make_unique<std::array<uint8_t,16384>>();
	auto templates=std::make_unique<std::array<uint8_t,12876>>();
	auto graphics=std::make_unique<std::array<uint8_t,65536>>();
	auto placements=std::make_unique<std::array<C::Placement,4096>>();
	auto profile=std::make_unique<RemasterProfile>();
	c->verifiedAlttpRom=c->indoors=true;c->dungeonTemplateData=templates->data();c->graphics=graphics->data();
	unsigned cases=0;
	const auto store=[](uint8_t *words,int cell,unsigned word) { words[2*cell]=word;words[2*cell+1]=word>>8; };
	for(unsigned bg:{0u,1u})for(unsigned flip=0;flip<4;++flip)for(unsigned start=0;start<3;++start) {
		const auto run=[&](bool partial,bool wrongPriority) {
			maps->fill(0);templates->fill(255);
			c->placementBackgroundIndex=bg;
			c->constructedMaps=maps->data();
			const unsigned offset=0x420+flip*10;
			const int direction=(flip==0 || flip==3)?-1:1;
			unsigned words[5];
			for(unsigned row=0;row<5;++row) {
				words[row]=(flip<<14)|(2<<10)|(0x41+row);
				store(templates->data()+offset,row,words[row]);
			}
			// Repeated intact row-major candidates far apart. Only the exact
			// 3x2 necessary words are evidence. Wrong priority remains wrong
			// even when the candidate index deliberately ignores that bit.
			for(int x:{9,53})for(int col:{0,1})for(unsigned row=start;row<start+3;++row) {
				const int cell=(25+direction*col+int(row))*64+x+col;
				const unsigned word=words[row]^((x==53 && col==1 && row==start+1 && wrongPriority)?0x2000:0);
				store(maps->data(),cell,word);
			}
			// One terminal column beside the intact pair may have only its
			// leading or trailing pair. Its overwritten center is not owned.
			const unsigned terminal=start<2?0:3;
			if(partial)for(unsigned row=terminal;row<terminal+2;++row)
				store(maps->data(),(25+2*direction+int(row))*64+11,words[row]);
			S9xRemasterDungeonBuildWork()={};
			S9xRemasterDungeonPlacements(*c,*profile,*placements);
			for(int x:{9,53})for(int col:{0,1})for(unsigned row=0;row<5;++row) {
				const auto &tile=(*placements)[(25+direction*col+int(row))*64+x+col];
				const bool owned=(x!=53 || !wrongPriority) && row>=start && row<start+3;
				require((tile.diagnosticWallTemplateOffset==offset)==owned,"three-row ownership ignored an overwrite or exact transform");
			}
			if(partial && ((start==0 && terminal==0) || (start==2 && terminal==3))) {
				for(unsigned row=0;row<5;++row) {
					const auto &tile=(*placements)[(25+2*direction+int(row))*64+11];
					require((tile.diagnosticWallTemplateOffset==offset)==(row>=terminal && row<terminal+2),"terminal partial-prefix/suffix changed its evidence scope");
				}
			}
			if(std::getenv("DIAGONAL_WITNESS_FULL"))for(const auto &tile:*placements)dungeonPlacementInventory(std::cout,tile);
			const auto &work=S9xRemasterDungeonBuildWork();
			if(!cases)std::cerr<<"diagonal strip/cap origins and terminal neighbor probes="<<work.diagonalStripOrigins<<'/'<<work.diagonalCapOrigins<<'/'<<work.diagonalTerminalNeighborProbes<<'\n';
			require(work.diagonalStripOrigins<=64 && work.diagonalCapOrigins<=64 && work.diagonalTerminalNeighborProbes<=32,
				"sparse exact words must bound diagonal candidate work");
			++cases;
		};
		run(false,false);run(true,true);
	}
	std::cout<<"PASS "<<cases<<" placed diagonal final-word cases\n";
} catch(const std::exception &e) { std::cerr<<e.what()<<'\n';return 1; }
