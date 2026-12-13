#include "../runtime/frame.h"
#include <cassert>

int main() {
	std::array<uint8_t,8192> attr;
	auto context=std::make_unique<RemasterDungeonFloorContext>();
	auto &c=*context;c.collisionAttributes=attr.data();c.verifiedAlttpRom=c.indoors=true;
	c.linkPlane=1;c.linkX=320;c.linkY=320;c.roomIndex=123;
	auto bytes=std::make_unique<std::array<uint8_t,0x20000>>();auto &ram=*bytes;
	ram[0x10]=7;ram[0x1b]=1;ram[0xa0]=123;
	// Slot 0: east small-key door. Empty space outside the narrow approach
	// and the overlapping wrong plane must not become ingress.
	const int origin=15*64+58;
	ram[0x1980]=0x1c;ram[0x19a0]=uint8_t(origin*2);ram[0x19a1]=(origin*2)>>8;ram[0x19c0]=3;
	attr.fill(1);
	for(int y=16;y<18;y++)for(int x=45;x<59;x++)attr[y*64+x]=0;
	for(int y=16;y<18;y++)for(int x=59;x<61;x++)attr[y*64+x]=0xf0;
	for(int y=15;y<20;y++)for(int x=45;x<64;x++)attr[4096+y*64+x]=0;
	for(int y=40;y<47;y++)for(int x=40;x<46;x++)attr[4096+y*64+x]=0;
	c.ingress=S9xRemasterExtractDungeonIngress(ram.data(),ram.size(),c.roomIndex);
	const auto reach=S9xRemasterBuildDungeonReachability(c);
	assert(reach && reach->qualified && reach->doors==1 && reach->stairArcs==0);
	assert(reach->body[0][16*64+45] && !reach->body[1][16*64+45]);
	assert(reach->body[1][42*64+42] && !reach->body[0][42*64+42]);
	assert(attr[16*64+59]==0xf0); // no change to game state
	assert(reach->equivalent((488+320)*497+320));
	assert(!reach->equivalent(120*497+472)); // a door is not Link's component
	attr[16*64+59]=1; // partially overwritten marker cannot open this slot
	const auto incomplete=S9xRemasterBuildDungeonReachability(c);
	assert(incomplete && incomplete->qualified && incomplete->doors==1);
	// A partly overwritten aperture is not a made-up walkthrough, and also
	// does not remove the independently legal inside start.
	assert(incomplete->body[0][16*64+45] && !incomplete->body[0][16*64+59]);
	assert(incomplete->body[1][42*64+42]); // positive Link evidence is retained
	attr[16*64+59]=0xf0;
	attr[0]=0x90; // layer-toggle trigger can exist without an ordinary slot
	const auto special=S9xRemasterBuildDungeonReachability(c);
	assert(special && !special->qualified && special->doors==1);
	ram[0x11]=2;
	c.ingress=S9xRemasterExtractDungeonIngress(ram.data(),ram.size(),c.roomIndex);
	assert(!c.ingress.available && !S9xRemasterBuildDungeonReachability(c));
	c.ingress=S9xRemasterExtractDungeonIngress(ram.data(),ram.size(),c.roomIndex,true);
	assert(c.ingress.available && c.ingress.slots[0]==0x1c);
}
