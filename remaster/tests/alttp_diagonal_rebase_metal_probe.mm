// Offscreen production Height/Normals readback from the pinned native pairs.
#define main diagonalLightingProbeMain
#include "../tools/lighting_critical_path_probe.mm"
#undef main

int main(int argc,char **argv) { @autoreleasepool { try {
 auto need=[](bool ok,const char *reason){if(!ok)throw std::runtime_error(reason);};
 need(argc==3,"short and composite S9XRMF input");
 metalDevice=MTLCreateSystemDefaultDevice();need(metalDevice,"Metal device");metalCommandQueue=[metalDevice newCommandQueue];
 NSError *error=nil;auto src=[NSString stringWithContentsOfFile:@"macosx/shaders.metal" encoding:NSUTF8StringEncoding error:&error];
 auto lib=[metalDevice newLibraryWithSource:src options:nil error:&error];need(lib,"production shaders");
 InitializeRemasterMetalPipelines(lib,MTLPixelFormatRGBA8Unorm);
 metalLayer=[CAMetalLayer layer];metalLayer.bounds=CGRectMake(0,0,8,8);
 presentationCallbackGate=std::make_shared<RemasterPresentationCallbackGate>();
 SetRemasterHeightPreviewRange(0,64);
 for(int which=1;which<=2;which++) {
  RemasterFrame band;need(S9xReadRemasterFrame(argv[which],band) && band.width==8 && band.height==8,"native frame capture");
  auto old=band;unsigned rebased=0;
  for(auto &i:old.tileInstances)if(i.diagonalBandPhase) {
   const auto phase=std::abs(i.diagonalBandPhase);i.heightOffset-=phase;
   i.hasPlacementHeight=i.diagonalBandPhase>0;
   for(auto &h:i.placementHeight)h+=phase;
   i.diagonalBandPhase=0;rebased++;
  }
  need(rebased>0,"normalized source absent");
  for(auto view:{RemasterLightingView::Height,RemasterLightingView::Normal}) {
   const auto draw=[&](const RemasterFrame &f){
    need(DrawRemasterFrame(f,RemasterDebugMode::Original,nullptr,true,view,false,false),"DrawRemasterFrame");DrainRemasterPresentation();
    auto tex=remasterResources[debugLastResourceSlot].output;need(tex,"Metal output");
    std::array<uint8_t,256> result{};[tex getBytes:result.data() bytesPerRow:32 fromRegion:MTLRegionMake2D(0,0,8,8) mipmapLevel:0];return result;
   };
   const auto before=draw(old),after=draw(band);
   need(before==after,"legacy/new Metal height or normal pixels differ");
   need(std::any_of(after.begin(),after.end(),[](auto v){return v!=0 && v!=255;}),"readback lacks geometry samples");
  }
 }
 std::cout<<"Native short/composite packets: production Metal Height and Normals byte-identical on all 64 texels each\n";
 return 0;
 } catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;} } }
