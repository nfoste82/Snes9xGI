// Exact complete matching004 maps with explicit research metadata. No room rule.
#include "../../runtime/remaster.h"
#include <iostream>
#include <stdexcept>
static void check(bool v,const char *s){if(!v)throw std::runtime_error(s);}
static std::vector<uint8_t> read(const std::string &p){std::ifstream f(p,std::ios::binary);check(bool(f),"input");return {std::istreambuf_iterator<char>(f),{}};}
int main(int argc,char **argv){try {
 check(argc==3,"usage: capture explicit-profile");std::string path=argv[1];auto in=read(path+".dungeon-input.bin"),tpl=read(path+".dungeon-templates.bin");
 RemasterProfile profile;std::vector<RemasterProfileDiagnostic> e;check(S9xRemasterLoadProfile(argv[2],profile,e),"profile");
 RemasterDungeonFloorContext c;c.verifiedAlttpRom=c.indoors=true;c.roomIndex=98;c.linkX=1220;c.linkY=3413;c.graphicsBase=c.bg1GraphicsBase=16384;
 c.constructedMaps=in.data()+8;c.graphics=in.data()+24584;c.collisionAttributes=in.data()+16392;c.dungeonTemplateData=tpl.data()+8;S9xRemasterDungeonStairsFromAttributes(c);
 auto tiles=std::make_unique<std::array<RemasterDungeonFloorContext::Placement,4096>>();
 auto map=std::make_unique<RemasterDungeonHeightMap>();auto lowerMap=std::make_unique<RemasterDungeonHeightMap>();
 auto words=std::make_unique<std::array<uint8_t,16384>>();std::copy_n(c.constructedMaps+8192,8192,words->begin());std::copy_n(c.constructedMaps,8192,words->begin()+8192);
 auto lower=c;lower.placementBackgroundIndex=0;lower.constructedMaps=words->data();S9xRemasterDungeonPlacements(lower,profile,*tiles);lower.placements=tiles->data();check(S9xRemasterBuildDungeonHeightMap(lower,50,*lowerMap),"lower solve");
 c.supportRelations=&lowerMap->authoredSupportRelations;c.wallSupportRelations=&lowerMap->authoredWallSupportRelations;
 S9xRemasterDungeonPlacements(c,profile,*tiles);c.placements=tiles->data();const int corner=7*64+22,high=6*64+22;
 check((*tiles)[corner].terminalCorner && (*tiles)[corner].wallTemplateOffset==0xc26,"owned terminal");
 check((*tiles)[high].highPerimeterFace && c.collisionAttributes[high]==4,"proved high04");
 auto authored=(*tiles)[corner].height;check(S9xRemasterBuildDungeonHeightMap(c,50,*map),"solve");
 check(map->offsets[corner]==16 && map->structuralPlaneOffsets[0][corner]==16,"corner16");
 check(map->structuralPlaneOffsets[1][corner]==255,"independent underpass");
 // Exact canonical max composition all64, including clipped corner tangent.
 for(int y=0;y<8;y++)for(int x=0;x<8;x++)check(authored[y*8+x]==std::max(7-x,7-y),"local preserved");
 (*tiles)[high].highPerimeterFace=false;S9xRemasterBuildDungeonHeightMap(c,50,*map);check(map->offsets[corner]==255,"unproved04 rejects");
 (*tiles)[high].highPerimeterFace=true;(*tiles)[high].wallTemplateOffset=0;S9xRemasterBuildDungeonHeightMap(c,50,*map);check(map->offsets[corner]==255,"missing template rejects");
 (*tiles)[high].wallTemplateOffset=0xba6;(*tiles)[high].height[7*8]++;S9xRemasterBuildDungeonHeightMap(c,50,*map);check(map->offsets[corner]==255,"inconsistent pixel rejects");
 std::cout<<"PASS exact06222/7: owned04high/max clipped boundary16, independent planes, missing-owner/template/one-pixel mismatch rejection\n";
 }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
