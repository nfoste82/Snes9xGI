// Real renderer and production Metal shaders, offscreen (no emulator or GUI).
#define main normalDebugProbeMain
#include "../tools/lighting_critical_path_probe.mm"
#undef main

int main() { @autoreleasepool { try {
	metalDevice=MTLCreateSystemDefaultDevice();
	metalCommandQueue=[metalDevice newCommandQueue];
	NSError *error=nil;
	auto source=[NSString stringWithContentsOfFile:@"macosx/shaders.metal" encoding:NSUTF8StringEncoding error:&error];
	auto library=[metalDevice newLibraryWithSource:source options:nil error:&error];
	if(!library)throw std::runtime_error(error.localizedDescription.UTF8String);
	InitializeRemasterMetalPipelines(library,MTLPixelFormatRGBA8Unorm);
	metalLayer=[CAMetalLayer layer];metalLayer.bounds=CGRectMake(0,0,256,8);
	presentationCallbackGate=std::make_shared<RemasterPresentationCallbackGate>();
	RemasterFrame f;f.width=256;f.height=8;
	f.profileRomSha256="66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb";
	f.originalRgb555.assign(2048,0x7c00);f.mainPixels.resize(2048);f.subPixels.resize(2048);
	f.shiftFieldsValid=true;
	auto add=[&](RemasterSourceType sourceType,unsigned bg,bool height,int normal) {
		RemasterFrameTileInstance i;i.tileId={f.tileInstances.size()+1,1,4};i.source=sourceType;i.sourceIndex=bg;
		f.tileInstances.push_back(i);
		RemasterFrameAssetMetadata m;m.tileId=i.tileId;m.hasHeight=height;m.hasNormals=normal>=0;
		for(size_t p=0;p<64;++p) {
			m.height[p]=p%8;
			if(normal==0)continue; // all-zero authored bytes are not absence
			m.normalXyz[p*3]=normal==1?128:255;m.normalXyz[p*3+1]=128;m.normalXyz[p*3+2]=normal==1?255:128;
		}
		f.assetMetadata.push_back(m);return uint32_t(f.tileInstances.size());
	};
	const auto bg=RemasterSourceType::Background,obj=RemasterSourceType::Object;
	const auto missing1=add(bg,0,true,-1),missing2=add(bg,1,false,-1),donor1=add(bg,0,true,2),donor2=add(bg,1,false,1);
	const auto sprite=add(obj,0,true,-1),zero=add(obj,0,false,0),ui=add(bg,0,false,-1),hud=add(bg,2,false,-1);
	const auto floor=add(bg,0,false,-1),terrain=add(bg,0,true,-1),oob=add(bg,0,true,-1);
	f.tileInstances[ui-1].material="ui";RemasterFrameMaterial m;m.name="ui";m.surfaceClass=RemasterSurfaceClass::UserInterface;f.materials.push_back(m);
	f.tileInstances[floor-1].supportedFloorBase=0;
	f.tileInstances[terrain-1].terrainOffset.normal={1,0,0};
	auto &boundary=f.tileInstances[oob-1];boundary.geometryStatus=RemasterOccurrenceGeometryStatus::Resolved;
	boundary.placementTileRole=RemasterTileRole::OutOfBounds;boundary.visualClaim={RemasterVisualClaimStatus::Solved,UINT64_MAX,1,0,true};
	boundary.hasPlacementNormals=true;boundary.placementNormalXyz=f.assetMetadata[donor2-1].normalXyz;
	auto ink=[&](uint32_t id,unsigned p) -> RemasterFramePixel {
		if(!id)return {};
		const auto &i=f.tileInstances[id-1];return {uint32_t(i.source)<<24|uint32_t(i.sourceIndex)<<16,id,uint8_t(p)};
	};
	const uint32_t front[]={missing1,missing2,sprite,zero,donor2,donor1,ui,hud,0,floor,terrain,oob,0};
	const uint32_t back[]={donor2,donor1,donor1,0,0,0,donor2,donor1,0,donor2,0,donor2,donor2};
	for(unsigned y=0;y<8;++y)for(unsigned x=0;x<104;++x) {
		const unsigned n=y*256+x,p=y*8+x%8;
		f.mainPixels[n]=ink(front[x/8],p);f.subPixels[n]=ink(back[x/8],p);
	}
	f.scenePixels=f.mainPixels;f.sceneRgb555=f.originalRgb555;
	// A missing context replaces real occurrence-local normals, including when a
	// lower BG can still supply the same lighting donor.
	auto &placed=f.tileInstances[missing1-1];placed.geometryStatus=RemasterOccurrenceGeometryStatus::Resolved;
	placed.hasPlacementNormals=true;placed.placementNormalXyz=f.assetMetadata[donor2-1].normalXyz;
	f.contextGeometry[missing1]={};
	auto draw=[&](RemasterLightingView view) {
		if(!DrawRemasterFrame(f,RemasterDebugMode::Original,nullptr,true,view,false,false))throw std::runtime_error("DrawRemasterFrame");
		DrainRemasterPresentation();std::vector<uint8_t> bytes(2048*4);
		[debugLastPresentationTexture getBytes:bytes.data() bytesPerRow:256*4 fromRegion:MTLRegionMake2D(0,0,256,8) mipmapLevel:0];
		return bytes;
	};
	int failures=0;
	auto expect=[&](const auto &pixels,unsigned x,std::array<int,3> rgb,const char *name) {
		const auto *p=pixels.data()+4*(3*256+x);
		for(unsigned c=0;c<3;++c)if(std::abs(int(p[c])-rgb[c])>1) {
			std::cerr<<name<<" x="<<x<<" actual="<<int(p[0])<<','<<int(p[1])<<','<<int(p[2])
				<<" expected="<<rgb[0]<<','<<rgb[1]<<','<<rgb[2]<<'\n';++failures;break;
		}
	};
	const std::array<int,3> purple{56,0,71},up{128,128,255},side{255,128,128},original{255,0,0};
	const auto normals=RemasterLightingView::Normal;
	auto pixels=draw(normals);
	expect(pixels,3,purple,"BG1 missing context over placement and BG2 donor");
	expect(pixels,11,purple,"BG2 missing over BG1 donor");
	expect(pixels,19,purple,"OBJ missing with sloped height over BG");
	expect(pixels,27,{54,54,54},"OBJ authored zero bytes");
	expect(pixels,35,up,"BG authored up");expect(pixels,43,side,"BG authored lateral");
	expect(pixels,51,original,"UI");expect(pixels,59,original,"HUD");expect(pixels,67,original,"no owner");
	expect(pixels,75,purple,"support floor");expect(pixels,83,purple,"terrain-only normal");expect(pixels,91,purple,"OOB automatic up");
	expect(pixels,99,up,"opening exposing BG2");
	draw(RemasterLightingView::Height);
	std::vector<float> surface(2048*4);
	[remasterResources[debugLastResourceSlot].surface getBytes:surface.data() bytesPerRow:256*4*sizeof(float) fromRegion:MTLRegionMake2D(0,0,256,8) mipmapLevel:0];
	const auto *n=surface.data()+4*(3*256+19)+1;
	if(n[0]!=0 || n[1]!=0 || n[2]!=1) {std::cerr<<"OBJ lighting normal "<<n[0]<<','<<n[1]<<','<<n[2]<<" expected +Z\n";++failures;}
	if(draw(normals)!=pixels) {std::cerr<<"view switch changed Normals\n";++failures;}
	f.contextGeometry[missing1].hasNormals=true;f.contextGeometry[missing1].normalXyz=f.assetMetadata[donor1-1].normalXyz;
	expect(draw(normals),3,side,"author with context");
	f.contextGeometry[missing1].hasNormals=false;expect(draw(normals),3,purple,"clear context normals");
	f.contextGeometry.erase(missing1);expect(draw(normals),3,up,"authored placement becomes effective");
	if(failures)return 1;
	std::cout<<"PASS actual production Normals Metal readback, context edits and OBJ lighting fallback\n";
	return 0;
	}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;} } }
