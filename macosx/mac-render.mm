/*****************************************************************************\
     Snes9x - Portable Super Nintendo Entertainment System (TM) emulator.
                This file is licensed under the Snes9x License.
   For further information, consult the LICENSE file in the root directory.
\*****************************************************************************/

/***********************************************************************************
  SNES9X for Mac OS (c) Copyright John Stiles

  Snes9x for Mac OS X

  (c) Copyright 2001 - 2011  zones
  (c) Copyright 2002 - 2005  107
  (c) Copyright 2002         PB1400c
  (c) Copyright 2004         Alexander and Sander
  (c) Copyright 2004 - 2005  Steven Seeger
  (c) Copyright 2005         Ryan Vogt
  (c) Copyright 2019         Michael Donald Buckley
 ***********************************************************************************/

#import <Cocoa/Cocoa.h>

#include "snes9x.h"
#include "cheats.h"
#include "memmap.h"
#include "apu.h"
#include "display.h"
#include "blit.h"
#include "remaster/runtime/remaster.h"
#include "remaster/runtime/held_lamp.h"
#include "remaster/runtime/direct_batches.h"
#include "remaster/runtime/sphere_samples.h"
#include "remaster/runtime/hidden_emitter_samples.h"
#include "remaster/runtime/room_debug_view.h"
#include "remaster/runtime/tile_type_overlay.h"
#include "remaster/runtime/placement_offset_debug.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <sys/time.h>
#include <unordered_map>

#include "mac-prefix.h"
#include "mac-os.h"
#include "mac-screenshot.h"
#include "mac-render.h"
#include "remaster-benchmark.h"
#include "remaster-notification.h"

typedef struct
{
	vector_float3 position;
	float radius;
	float intensity;
	uint32_t sampleCount;
	uint32_t firstSample;
	uint32_t hideSource;
	vector_float3 color;
} RemasterGpuLight;
static_assert(sizeof(RemasterGpuLight) == 64 && offsetof(RemasterGpuLight, color) == 48,
	"Metal sphere-light ABI");

// Opt-in metrics stage counters. Each producing frame owns its sample buffer,
// so asynchronous completions cannot resolve another frame's samples.
struct RemasterGpuStageCounters
{
	id buffer = nil; // API use is guarded below; supports the legacy deployment target.
	std::vector<std::string> names;

	RemasterGpuStageCounters(id<MTLDevice> device)
	{
		// Stage-boundary sampling can perturb GPU scheduling substantially. A
		// normal bounded CPU/GPU-duration capture must not silently enable it.
		if (RemasterLightingTrace::boundedActive().load(std::memory_order_relaxed) &&
			!std::getenv("S9X_REMASTER_PROFILE_GPU_STAGES")) return;
		if ((!RemasterBenchmarkActive() && !S9xRemasterPerformanceMetricsEnabled() && !RemasterLightingTrace::enabled()) ||
			std::getenv("S9X_REMASTER_DISABLE_STAGE_COUNTERS")) return;
		if (@available(macOS 11.0, *))
			if ([device supportsCounterSampling:MTLCounterSamplingPointAtStageBoundary])
				for (id<MTLCounterSet> set in device.counterSets)
					if ([set.name isEqualToString:MTLCommonCounterSetTimestamp])
					{
						MTLCounterSampleBufferDescriptor *descriptor = [MTLCounterSampleBufferDescriptor new];
						descriptor.counterSet = set;
						descriptor.storageMode = MTLStorageModeShared;
						descriptor.sampleCount = 512; // All seven standard benchmark cases fit.
						buffer = [device newCounterSampleBufferWithDescriptor:descriptor error:nil];
						break;
					}
	}

	id<MTLComputeCommandEncoder> encoder(id<MTLCommandBuffer> command, const char *name)
	{
		if (@available(macOS 11.0, *))
			if (buffer && names.size() < 256)
			{
				MTLComputePassDescriptor *descriptor = [MTLComputePassDescriptor new];
				descriptor.sampleBufferAttachments[0].sampleBuffer = buffer;
				descriptor.sampleBufferAttachments[0].startOfEncoderSampleIndex = names.size() * 2;
				descriptor.sampleBufferAttachments[0].endOfEncoderSampleIndex = names.size() * 2 + 1;
				names.emplace_back(name);
				return [command computeCommandEncoderWithDescriptor:descriptor];
			}
		return [command computeCommandEncoder];
	}
};

static MTLSize RemasterTransportThreads()
{
	// Sweep execution layout without changing sources, geometry, or sample order.
	// The override is restricted to benchmark mode for reproducible experiments.
	if (RemasterBenchmarkActive())
		if (const char *value = std::getenv("S9X_REMASTER_TRANSPORT_THREADS"))
		{
			unsigned x = 0, y = 0;
			if (sscanf(value, "%ux%u", &x, &y) == 2 && x && y && x <= 32 && y <= 8 && x * y <= 64)
				return MTLSizeMake(x, y, 1);
		}
	return MTLSizeMake(8, 8, 1);
}

// Capture a single deterministic benchmark frame, including resource uploads.
// The guard ends capture after GPU completion (or any early return).
struct RemasterBenchmarkGpuCapture
{
	bool started = false;
	RemasterBenchmarkGpuCapture(id<MTLCommandQueue> queue)
	{
		static bool attempted = false; // Producer is serialized by renderMutex.
		const char *path = std::getenv("S9X_REMASTER_GPU_CAPTURE");
		if (!path || attempted || !RemasterBenchmarkActive() ||
			!RemasterBenchmarkDeterministicPresentation()) return;
		const auto tag = GetRemasterBenchmarkTag();
		unsigned targetFrame = 0;
		if (const char *value = std::getenv("S9X_REMASTER_GPU_CAPTURE_FRAME"))
			targetFrame = static_cast<unsigned>(std::strtoul(value, nullptr, 10));
		if (!tag.measured || tag.caseIndex != 0 || tag.frame < targetFrame) return;
		attempted = true;
		if (@available(macOS 10.15, *))
		{
			MTLCaptureManager *manager = [MTLCaptureManager sharedCaptureManager];
			MTLCaptureDescriptor *descriptor = [MTLCaptureDescriptor new];
			descriptor.captureObject = queue;
			descriptor.destination = MTLCaptureDestinationGPUTraceDocument;
			descriptor.outputURL = [NSURL fileURLWithPath:[NSString stringWithUTF8String:path]];
			NSError *error = nil;
			started = [manager startCaptureWithDescriptor:descriptor error:&error];
			NSLog(@"Remaster GPU capture case=%d frame=%u: %@", tag.caseIndex, tag.frame,
				started ? descriptor.outputURL.path : error.localizedDescription);
		}
	}
	~RemasterBenchmarkGpuCapture()
	{
		if (@available(macOS 10.15, *))
			if (started) [[MTLCaptureManager sharedCaptureManager] stopCapture];
	}
};

typedef struct
{
	uint32_t width;
	uint32_t height;
	uint32_t view;
	uint32_t lightCount;
	uint32_t passIndex;
	uint32_t diagnosticStage;
	float indirectRoughness;
	float originalSceneContribution;
	float heightPreviewMultiplier;
	float padding;
	uint32_t sampleIndex;
	uint32_t sampleCount;
	uint32_t randomSeed;
	float reflectanceBoost;
	vector_float4 cameraDirection;
	vector_float4 debugPositionRadius;
	vector_float4 debugColorIntensity;
	vector_float4 heightPreviewRange;
	vector_float4 directionalDirection;
	vector_float4 directionalColorBrightness;
} RemasterLightingUniforms;

static_assert(sizeof(RemasterLightingUniforms) == 160 &&
	offsetof(RemasterLightingUniforms, cameraDirection) == 64, "Metal uniform ABI");

struct RemasterRadianceMetrics
{
	double sum[3] = {};
	float peak[3] = {};
	size_t nonzeroPixels = 0;
	size_t significantPixels = 0;
	size_t minX = SIZE_MAX;
	size_t minY = SIZE_MAX;
	size_t maxX = 0;
	size_t maxY = 0;
};

static float RemasterHalfToFloat (uint16_t bits)
{
	__fp16 value;
	static_assert(sizeof(value) == sizeof(bits), "half-float size");
	std::memcpy(&value, &bits, sizeof(value));
	return value;
}

static RemasterRadianceMetrics MeasureRemasterRadiance (id<MTLTexture> texture)
{
	RemasterRadianceMetrics metrics;
	if (!texture || texture.pixelFormat != MTLPixelFormatRGBA16Float)
		return metrics;
	const size_t width = texture.width;
	const size_t height = texture.height;
	std::vector<uint16_t> pixels(width * height * 4);
	[texture getBytes:pixels.data() bytesPerRow:width * 4 * sizeof(uint16_t)
		fromRegion:MTLRegionMake2D(0, 0, width, height) mipmapLevel:0];
	for (size_t pixel = 0; pixel < width * height; pixel++)
	{
		bool nonzero = false;
		float maximumChannel = 0.0f;
		for (size_t channel = 0; channel < 3; channel++)
		{
			const float value = RemasterHalfToFloat(pixels[pixel * 4 + channel]);
			if (!std::isfinite(value) || value <= 0.0f)
				continue;
			metrics.sum[channel] += value;
			metrics.peak[channel] = std::max(metrics.peak[channel], value);
			maximumChannel = std::max(maximumChannel, value);
			nonzero = true;
		}
		metrics.nonzeroPixels += nonzero;
		if (maximumChannel >= 1.0f / 4096.0f)
		{
			const size_t x = pixel % width;
			const size_t y = pixel / width;
			metrics.significantPixels++;
			metrics.minX = std::min(metrics.minX, x);
			metrics.minY = std::min(metrics.minY, y);
			metrics.maxX = std::max(metrics.maxX, x);
			metrics.maxY = std::max(metrics.maxY, y);
		}
	}
	return metrics;
}

static void LogRemasterRadianceMetrics (const char *label, uint32_t bounce,
	const RemasterRadianceMetrics &metrics, const RemasterRadianceMetrics *previous = nullptr)
{
	const double delta = previous ?
		(metrics.sum[0] + metrics.sum[1] + metrics.sum[2]) -
		(previous->sum[0] + previous->sum[1] + previous->sum[2]) : 0.0;
	const size_t minX = metrics.significantPixels ? metrics.minX : 0;
	const size_t minY = metrics.significantPixels ? metrics.minY : 0;
	NSLog(@"Remaster GI %s %u: sum=(%.9g, %.9g, %.9g) peak=(%.9g, %.9g, %.9g) nonzero=%zu significant=%zu bounds=(%zu,%zu)-(%zu,%zu) delta=%.9g",
		label, bounce, metrics.sum[0], metrics.sum[1], metrics.sum[2], metrics.peak[0], metrics.peak[1],
		metrics.peak[2], metrics.nonzeroPixels, metrics.significantPixels, minX, minY, metrics.maxX, metrics.maxY, delta);
}

#include "../remaster/runtime/surface_mesh_material.h"
#include "../remaster/runtime/surface_mesh_cache.h"
#include "../remaster/runtime/surface_mesh_debug.h"
#include "../remaster/runtime/lighting_field_cache.h"
#include "../remaster/runtime/field_upload_cache.h"
#include "../remaster/runtime/emitter_patches.h"

static void S9xInitMetal (void);
static void S9xDeinitMetal(void);
static bool S9xPutImageMetal (int, int, const uint16 *, size_t, const uint32_t *, size_t,
	const uint8_t *, size_t, RemasterDebugMode, const uint8_t * = nullptr,
	const uint8_t * = nullptr, const float * = nullptr, const float * = nullptr, const uint8_t * = nullptr,
	const uint8_t * = nullptr, const float * = nullptr,
	const std::vector<RemasterGpuLight> * = nullptr, bool = false,
	RemasterLightingView = RemasterLightingView::Composite, uint8_t = 0, float = 1.0f,
	float = 0.65f, float = 8.0f, float = 0.0f, uint8_t = 1,
	const std::array<float, 3> * = nullptr, int = -1, bool = true,
	const std::vector<RemasterSurfaceMesh::Cell> * = nullptr, const RemasterFrame * = nullptr,
	const std::vector<RemasterSurfaceMesh::Sample> * = nullptr,
	const std::vector<uint8_t> * = nullptr,
	const std::vector<RemasterVisibleChannelSelection> * = nullptr,
	const uint8_t * = nullptr);

static int					whichBuf          = 0;
static int					textureNum        = 0;
static int					prevBlitWidth, prevBlitHeight;
static int					imageWidth[2], imageHeight[2];
static int					nx                = 2;

typedef struct
{
    vector_float2 position;
    vector_float2 textureCoordinate;
} MetalVertex;

@interface MetalLayerDelegate: NSObject<CALayerDelegate, NSViewLayerContentScaleDelegate>
@end

@implementation MetalLayerDelegate
- (BOOL)layer:(CALayer *)layer shouldInheritContentsScale:(CGFloat)newScale fromWindow:(NSWindow *)window
{
	return YES;
}

@end

CAMetalLayer    			*metalLayer = nil;
MetalLayerDelegate			*layerDelegate = nil;
id<MTLDevice>   			metalDevice = nil;
id<MTLTexture>  			metalTexture = nil;
id<MTLCommandQueue>			metalCommandQueue = nil;
id<MTLRenderPipelineState>	metalPipelineState = nil;
id<MTLComputePipelineState>	remasterLightingPipelineState = nil;
static id<MTLComputePipelineState> remasterPlacementOffsetsPipelineState = nil;
static id<MTLComputePipelineState> remasterNormalsDebugPipelineState = nil;
id<MTLComputePipelineState>	remasterVisibilityBlocksPipelineState = nil;
id<MTLComputePipelineState>	remasterIndirectPipelineState = nil;
id<MTLComputePipelineState>	remasterPrepareDirectPipelineState = nil;
id<MTLComputePipelineState>	remasterDirectTransportPipelineState = nil;
id<MTLComputePipelineState> remasterBatchedDirectPipelineState = nil;
id<MTLComputePipelineState> remasterSampledDirectPipelineState = nil;
id<MTLComputePipelineState> remasterHybridDirectPipelineState = nil;
struct RemasterHybridConfig {
	float tau = 0.02f;
	uint32_t tailSamples = 8, seed = 0, clustered = 0;
	uint32_t counts = 0;
	float exactRadius = 0;
	uint32_t reserved0 = 0, reserved1 = 0;
};

// Resolve once per frame, after captured/profile settings and before any source
// preparation or result-key construction. A future room override belongs before
// the environment layer here; benchmark overrides always have final precedence.
static RemasterHybridConfig RemasterEffectiveHybridSettings(const RemasterFrame *frame, bool &enabled)
{
	RemasterHybridConfig config;
	const auto settings = frame ? frame->hybridDirect : RemasterHybridDirectSettings{};
	config.tau = settings.cutoff;
	config.tailSamples = settings.tailSamples;
	enabled = settings.enabled;
	if (const char *value = std::getenv("S9X_REMASTER_HYBRID_DIRECT")) enabled = strcmp(value,"0") != 0;
	auto number = [](const char *key, float fallback, float low, float high) {
		const char *text = std::getenv(key);
		if (!text) return fallback;
		char *end = nullptr;
		const float value = std::strtof(text,&end);
		return end != text && !*end && std::isfinite(value) && value >= low && value <= high ? value : fallback;
	};
	config.tau = number("S9X_REMASTER_HYBRID_TAU",config.tau,0,1);
	config.tailSamples = uint32_t(number("S9X_REMASTER_HYBRID_TAIL_SAMPLES",float(config.tailSamples),1,4096));
	config.seed = uint32_t(number("S9X_REMASTER_HYBRID_SEED",0,0,16777215));
	config.exactRadius = number("S9X_REMASTER_HYBRID_EXACT_RADIUS",0,0,4096);
#ifdef REMASTER_OFFLINE_RENDERER
	config.reserved1 = std::getenv("S9X_REMASTER_HYBRID_VISIBILITY_ABLATION") ? 1 : 0;
#endif
	config.counts = std::getenv("S9X_REMASTER_HYBRID_COUNTS") ? 1 : 0;
	return config;
}
id<MTLComputePipelineState> remasterDirectionalPipelineState = nil;
id<MTLComputePipelineState> remasterPreparePatchesPipelineState = nil;
id<MTLComputePipelineState> remasterClusteredDirectPipelineState = nil;
id<MTLComputePipelineState> remasterClusteredBatchedPipelineState = nil;
id<MTLComputePipelineState> remasterReduceDirectPipelineState = nil;
id<MTLComputePipelineState> remasterClearIndirectSeedPipelineState = nil;
id<MTLComputePipelineState> remasterBatchedIndirectPipelineState = nil;
id<MTLComputePipelineState>	remasterSourcePowerLeavesPipelineState = nil;
id<MTLComputePipelineState>	remasterSourcePowerReducePipelineState = nil;
id<MTLComputePipelineState>	remasterSampledIndirectPipelineState = nil;
id<MTLComputePipelineState>	remasterCompositePipelineState = nil;
id<MTLComputePipelineState>	remasterHighlightPipelineState = nil;
static std::atomic<bool> liveRemasterPresentationEnabled(false);
static std::atomic<RemasterLightingView> liveRemasterLightingView(RemasterLightingView::Composite);
static std::atomic<uint64_t> remasterHeightPreviewRange { (uint64_t(32) << 32) };
static std::mutex debugLightMutex;
static RemasterDebugLight debugLight;

void SetRemasterDebugLight (const RemasterDebugLight &light)
{
	std::lock_guard<std::mutex> lock(debugLightMutex);
	debugLight = light;
}

RemasterDebugLight GetRemasterDebugLight ()
{
	std::lock_guard<std::mutex> lock(debugLightMutex);
	return debugLight;
}
static constexpr size_t remasterResourceSlotCount = 3;
struct RemasterMetalResources
{
	std::atomic<bool> inUse { false };
	id<MTLDevice> device = nil;
	NSUInteger width = 0;
	NSUInteger height = 0;
	id<MTLTexture> source = nil;
	id<MTLTexture> occlusion = nil;
	id<MTLTexture> emission = nil;
	id<MTLTexture> heightField = nil;
	id<MTLTexture> savedOffsets = nil, savedOffsetsOutput = nil;
	id<MTLTexture> normalsDebugMask = nil, normalsDebugSurface = nil, normalsDebugOutput = nil;
	id<MTLTexture> participation = nil;
	id<MTLTexture> oppositeFacing = nil;
	id<MTLTexture> surface = nil;
	id<MTLTexture> reflectance = nil;
	id<MTLTexture> visibilityBlocks = nil;
	id<MTLTexture> output = nil;
	id<MTLTexture> direct = nil;
	id<MTLTexture> bounce[2] = {};
	id<MTLTexture> indirect[2] = {};
	id<MTLTexture> directResult = nil;
	// Exact slot-local identity; valid only after a successful GPU completion.
	std::atomic<bool> directResultValid { false };
	std::vector<uint8_t> directResultKey;
	id<MTLBuffer> sourcePower = nil;
	id<MTLBuffer> mesh = nil;
	id<MTLBuffer> directSources = nil;
	id<MTLBuffer> directSamples = nil;
	id<MTLBuffer> emitterPatches = nil;
	id<MTLBuffer> directPartials = nil;
	id<MTLBuffer> sceneLights = nil;
	RemasterFieldUploadCache sceneLightUploads;
	uint32_t sourceLeafCount = 0;
	std::array<RemasterFieldUploadCache, 8> fieldUploads;
	bool shiftValid=false;
	std::array<int,2> shiftX{},shiftY{};
	uint32_t shiftRoom=0,shiftPlane=0,shiftMode=0;
	std::array<id<MTLTexture>,7> shiftSpare{};
	id<MTLBuffer> meshSpare=nil, shiftStaging=nil;
};
#include "remaster-per-ray-cache.h"
static RemasterMetalResources remasterResources[remasterResourceSlotCount];
// Immutable once committed: never alias a rotating slot's writable result.
// renderMutex serializes encoding; this mutex also covers the presentation worker.
struct RemasterSharedDirectResult {
	id<MTLTexture> texture = nil;
	id<MTLDevice> device = nil;
	id<MTLCommandQueue> queue = nil;
	id<MTLCommandBuffer> producer = nil;
	std::vector<uint8_t> key;
	std::array<std::vector<uint8_t>, 8> fields;
	uint64_t generation = 0;
};
static std::mutex sharedDirectMutex;
static std::shared_ptr<RemasterSharedDirectResult> sharedDirectResult;
static uint64_t sharedDirectGeneration = 0;
static uint32_t remasterRandomSeed = 0;
static int benchmarkLastResourceSlot = -1;
static int debugLastResourceSlot = -1;
static id<MTLTexture> debugLastOutputTexture;
#ifdef REMASTER_OFFLINE_RENDERER
static id<MTLTexture> debugLastPresentationTexture; // offline post-highlight readback
#endif
// Serialize producers and lifecycle changes, not the drawable-waiting worker.
static std::recursive_mutex renderMutex;
// Drawable notifications can arrive after command-buffer completion. Capturing
// this gate keeps late notifications away from destroyed process-global state.
struct RemasterPresentationCallbackGate
{
	std::mutex mutex;
	bool active = true;
};
static std::shared_ptr<RemasterPresentationCallbackGate> presentationCallbackGate;
static dispatch_queue_t presentationQueue = dispatch_queue_create("org.snes9x.presentation", DISPATCH_QUEUE_SERIAL);
static std::atomic<uint64_t> droppedRemasterPresentations { 0 };
static std::mutex remasterResourceMutex;
static std::condition_variable remasterResourceAvailable;

// Caller must exclusively own the completion-gated resource slot. Both the
// production renderer and offline GPU lifetime regression use this allocation
// and exact-record upload path (including the empty dummy record).
static id<MTLBuffer> UploadRemasterSceneLights(RemasterMetalResources &resources,
	const std::vector<RemasterGpuLight> &lights, RemasterLightingTrace::Frame *trace)
{
	const RemasterGpuLight empty={};
	const size_t count=std::max<size_t>(1,lights.size()), bytes=count*sizeof(RemasterGpuLight);
	if(!resources.sceneLights || resources.sceneLights.length<bytes) {
		if(trace)trace->allocations++;
		resources.sceneLights=[metalDevice newBufferWithLength:bytes options:MTLResourceStorageModeShared];
		resources.sceneLightUploads={};
	}
	if(!resources.sceneLights)return nil;
	const void *data=lights.empty()?&empty:lights.data();
	resources.sceneLightUploads.update(data,sizeof(RemasterGpuLight),count,[&](size_t first,size_t rows) {
		if(trace)trace->uploadBytes+=rows*sizeof(RemasterGpuLight);
		memcpy(static_cast<uint8_t*>(resources.sceneLights.contents)+first*sizeof(RemasterGpuLight),
			static_cast<const uint8_t*>(data)+first*sizeof(RemasterGpuLight),rows*sizeof(RemasterGpuLight));
	});
	return resources.sceneLights;
}

static int AcquireRemasterResourceSlot (bool wait)
{
	std::unique_lock<std::mutex> lock(remasterResourceMutex);
	auto available = [] {
		for (const RemasterMetalResources &resources : remasterResources)
			if (!resources.inUse.load(std::memory_order_relaxed))
				return true;
		return false;
	};
	if (wait)
		remasterResourceAvailable.wait(lock, available);
	else if (!available())
		return -1;
	for (size_t slot = 0; slot < remasterResourceSlotCount; slot++)
		if (!remasterResources[slot].inUse.exchange(true, std::memory_order_relaxed))
			return static_cast<int>(slot);
	return -1;
}

static void ReleaseRemasterResourceSlot (int slot)
{
	if (slot < 0)
		return;
	{
		std::lock_guard<std::mutex> lock(remasterResourceMutex);
		remasterResources[slot].inUse.store(false, std::memory_order_relaxed);
	}
	remasterResourceAvailable.notify_one();
}

void DrainRemasterPresentation()
{
	std::lock_guard<std::recursive_mutex> lock(renderMutex);
	dispatch_sync(presentationQueue, ^{});
	int slots[remasterResourceSlotCount];
	for (size_t i = 0; i < remasterResourceSlotCount; i++) slots[i] = AcquireRemasterResourceSlot(true);
	for (int slot : slots) ReleaseRemasterResourceSlot(slot);
}

void ResetRemasterBenchmarkSampling()
{
	remasterRandomSeed = 0;
}

bool SaveRemasterBenchmarkImage(const std::string &path)
{
	if (benchmarkLastResourceSlot < 0) return false;
	id<MTLTexture> texture = remasterResources[benchmarkLastResourceSlot].output;
	if (!texture) return false;
	NSBitmapImageRep *image = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr
		pixelsWide:texture.width pixelsHigh:texture.height bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES
		isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:texture.width * 4 bitsPerPixel:32];
	if (!image) return false;
	[texture getBytes:image.bitmapData bytesPerRow:image.bytesPerRow
		fromRegion:MTLRegionMake2D(0, 0, texture.width, texture.height) mipmapLevel:0];
	NSData *png = [image representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
	return [png writeToFile:[NSString stringWithUTF8String:path.c_str()] atomically:YES];
}

bool SaveRemasterDebugPixels(const std::string &path)
{
	std::lock_guard<std::recursive_mutex> lock(renderMutex);
	if (debugLastResourceSlot < 0) return false;
	id<MTLTexture> texture = debugLastOutputTexture;
	if (!texture) return false;
	std::vector<uint8_t> pixels(texture.width * texture.height * 4);
	[texture getBytes:pixels.data() bytesPerRow:texture.width * 4
		fromRegion:MTLRegionMake2D(0, 0, texture.width, texture.height) mipmapLevel:0];
	std::ofstream out(path, std::ios::binary);
	out.write(reinterpret_cast<const char *>(pixels.data()), pixels.size());
	return bool(out);
}

struct RemasterResourceSlotGuard
{
	explicit RemasterResourceSlotGuard (int value) : slot(value) {}
	~RemasterResourceSlotGuard () { ReleaseRemasterResourceSlot(slot); }
	void disarm () { slot = -1; }
	int slot;
};

void InitGraphics (void)
{
	if (!S9xBlitFilterInit()      |
		!S9xBlit2xSaIFilterInit() |
		!S9xBlitHQ2xFilterInit()  |
		!S9xBlitNTSCFilterInit())
		QuitWithFatalError(@"render 02");

	switch (videoMode)
	{
		default:
		case VIDEOMODE_NTSC_C:
		case VIDEOMODE_NTSC_TV_C:
			S9xBlitNTSCFilterSet(&snes_ntsc_composite);
			break; 

		case VIDEOMODE_NTSC_S:
		case VIDEOMODE_NTSC_TV_S:
			S9xBlitNTSCFilterSet(&snes_ntsc_svideo);
			break; 

		case VIDEOMODE_NTSC_R:
		case VIDEOMODE_NTSC_TV_R:
			S9xBlitNTSCFilterSet(&snes_ntsc_rgb);
			break; 

		case VIDEOMODE_NTSC_M:
		case VIDEOMODE_NTSC_TV_M:
			S9xBlitNTSCFilterSet(&snes_ntsc_monochrome);
			break;
	}
}

void DeinitGraphics (void)
{
	S9xBlitNTSCFilterDeinit();
	S9xBlitHQ2xFilterDeinit();
	S9xBlit2xSaIFilterDeinit();
	S9xBlitFilterDeinit();
}

void DrawFreezeDefrostScreen (uint8 *draw)
{
	const int w = SNES_WIDTH << 1, h = SNES_HEIGHT << 1;
	S9xPutImageMetal(w, h, (uint16 *)draw, w, nullptr, 0, nullptr, 0, RemasterDebugMode::Original);
}

// Opt-in bounded companion to the core stair trace. No GPU readback or changes
// to scheduling: distinguish stock fallback, dropped frames and transport work.
static void TraceRemasterStairPresentation(const char *event, int width, int height,
	int slot, size_t lights = 0, uint32_t emitters = 0, uint32_t samples = 0)
{
	const char *path = std::getenv("S9X_REMASTER_STAIR_LIGHT_TRACE");
	if (!path || !*path) return;
	// The core creates this file at the first stair handler, preserving the
	// bounded window while the user navigates to the stairs.
	if (!std::ifstream(path).good()) return;
	static std::mutex mutex;
	std::lock_guard<std::mutex> lock(mutex);
	static std::string previousPath;
	static unsigned count = 0;
	if (previousPath != path) { previousPath = path; count = 0; }
	if (count >= 2400) return;
	std::ofstream out(std::string(path) + ".presentation.jsonl", std::ios::app);
	if (out) out << "{\"event\":\"" << event << "\",\"sequence\":" << count++
		<< ",\"width\":" << width << ",\"height\":" << height << ",\"slot\":" << slot
		<< ",\"lights\":" << lights << ",\"emitters\":" << emitters
		<< ",\"samples\":" << samples << "}\n";
}

bool DrawRemasterFrame (const RemasterFrame &frame, RemasterDebugMode debugMode,
	const std::vector<RemasterTileContentId> *selectedTiles, bool lighting, RemasterLightingView lightingView,
	bool asynchronous, bool displayLiveMessages)
{
	if(lighting && !frame.fullGeometry)return false;
	auto trace=frame.lightingTrace;
	trace.bounces=frame.indirectBounceCount;trace.connections=frame.samplesPerFrame;
	trace.representatives=frame.representativeEmitters;trace.directional=frame.directionalLight.enabled;
	if(RemasterLightingTrace::legacyEnabled() && !trace.id) {
		trace.id=RemasterLightingTrace::nextId(); trace.begin=RemasterLightingTrace::now();
	}
	RemasterLightingTrace::Scope fieldTimer(&trace,RemasterLightingTrace::Fields);
	RemasterLightingTrace::Scope lockTimer(&trace,RemasterLightingTrace::LockWait);
	const bool panelMetrics = S9xRemasterPerformanceMetricsEnabled() || std::getenv("S9X_REMASTER_FRAME_METRICS");
	const auto fieldPreparationStarted = std::chrono::steady_clock::now();
	std::lock_guard<std::recursive_mutex> lock(renderMutex);
	lockTimer.stop();
	if (asynchronous && !liveRemasterPresentationEnabled.load(std::memory_order_relaxed))
		return true;
	if (frame.width > INT_MAX || frame.height > INT_MAX ||
		!S9xRemasterFrameHasPixelData(frame, frame.width, frame.height))
		return false;
	// The GI debug cycle shares the authored-type overlay with the View menu.
	if (lighting && lightingView == RemasterLightingView::MetadataTypes)
		debugMode = RemasterDebugMode::TileTypes;
	// Surface diagnostics are presentation-only, never lighting albedo.
	if (debugMode == RemasterDebugMode::TileTypes || debugMode == RemasterDebugMode::FloorWalls)
	{
		lighting = false;
		asynchronous = false;
	}
	else if (lighting)
		debugMode = RemasterDebugMode::Original;
	const bool meshView = lighting && lightingView == RemasterLightingView::Mesh;
	if (meshView) asynchronous = false;
	RemasterLightingTrace::Scope slotTimer(&trace,RemasterLightingTrace::SlotWait);
	const int resourceSlot = lighting && !meshView ? AcquireRemasterResourceSlot(!asynchronous) : -1;
	slotTimer.stop();
	if (lighting && !meshView && resourceSlot < 0)
	{
		fieldTimer.stop();
		RemasterLiveTrace::renderer(trace,false);
		if(trace.id)if(const char *path=std::getenv("S9X_REMASTER_LIGHTING_TRACE")) {
			std::ofstream out(std::string(path)+".drops",std::ios::app);
			out<<"{\"frame_id\":"<<trace.id<<",\"reason\":\"slot_drop\"}\n";
		}
		TraceRemasterStairPresentation("slot_drop", frame.width, frame.height, resourceSlot, frame.lights.size());
		droppedRemasterPresentations.fetch_add(1, std::memory_order_relaxed);
		return true;
	}
	const auto fieldWorkStarted = std::chrono::steady_clock::now();
	double meshMs = 0.0;
	// Serialized by renderMutex; CPU data is copied into the resource slot before
	// presentation is queued. Retain capacity, but reset every frame's contents.
	static std::vector<uint32_t> owners;
	const bool useScene = lighting && frame.scenePixels.size() == frame.mainPixels.size() &&
		frame.sceneRgb555.size() == frame.originalRgb555.size();
	const auto &scenePixels = useScene ? frame.scenePixels : frame.mainPixels;
	RemasterLightingTrace::Scope sceneTimer(&trace,RemasterLightingTrace::Scene);
	static std::vector<uint16_t> sceneColors;
	if (useScene)
	{
		S9xRemasterPrepareHeldLampSceneColors(frame, sceneColors);
	}
	sceneTimer.stop();
	RemasterLightingTrace::Scope ownersTimer(&trace,RemasterLightingTrace::Owners);
	owners.clear();
	owners.reserve(frame.mainPixels.size());
	for (const RemasterFramePixel &pixel : scenePixels)
		owners.push_back(pixel.owner);
	ownersTimer.stop();
	RemasterLightingTrace::Scope highlightsTimer(&trace,RemasterLightingTrace::Highlights);
	static std::vector<uint8_t> highlights;
	highlights.clear();
	if (frame.placementOffsetSelection) {
		trace.highlightPath=2;trace.highlightCount=frame.selectedContextInstances.size();
		highlights.assign(frame.mainPixels.size(),0);
		for(size_t n=0;n<highlights.size();++n)
			if(frame.selectedContextInstances.count(S9xRemasterPlacementOffsetPick(frame,n)))highlights[n]=1;
	}
	else if (frame.obstacleLocationSelection) {
		trace.highlightPath=1;trace.highlightCount=frame.selectedObstacleInstances.size();
		highlights.assign(frame.mainPixels.size(), 0);
		for (uint32_t y=0;y<frame.height;y++) for (uint32_t x=0;x<frame.width;x++) {
			const auto *instance=S9xRemasterFrameVisibleInstanceAt(frame,x,y);
			if (instance && frame.selectedObstacleInstances.count(uint32_t(instance-frame.tileInstances.data()+1)))
				highlights[size_t(y)*frame.width+x]=1;
		}
	}
	else if (frame.contextLocationSelection || !frame.selectedContextInstances.empty()) {
		trace.highlightPath=2;trace.highlightCount=frame.selectedContextInstances.size();
		highlights.assign(frame.mainPixels.size(), 0);
		for (uint32_t y=0;y<frame.height;y++) for (uint32_t x=0;x<frame.width;x++) {
			const auto *pixel=S9xRemasterFrameVisibleTilePixelAt(frame,x,y);
			if (pixel && frame.selectedContextInstances.count(pixel->instanceId))
				highlights[size_t(y)*frame.width+x]=1;
		}
	}
	else if (selectedTiles && !selectedTiles->empty())
	{
		trace.highlightPath=3;trace.highlightCount=selectedTiles->size();
		highlights.assign(frame.mainPixels.size(), 0);
		for (const RemasterTileContentId &tileId : *selectedTiles)
			for (uint32_t offset : S9xRemasterFrameVisibleOccurrences(frame, tileId))
				highlights[offset] = 1;
	}
	highlightsTimer.stop();
	static RemasterLightingFieldCache fieldCache;
	static std::vector<float> placementOffsetField;
	static std::vector<float> reconstructedHeightField;
	auto &lightingField = fieldCache.occlusion;
	auto &emissionField = fieldCache.emission;
	auto &participationField = fieldCache.participation;
	auto &oppositeFacingField = fieldCache.opposite;
	auto &authoredNormals = fieldCache.authoredNormals;
	auto &heightField = fieldCache.height;
	auto &surfaceField = fieldCache.surface;
	auto &reflectanceField = fieldCache.reflectance;
	auto &emissionDepths = fieldCache.depths;
	auto &emissionOmnidirectional = fieldCache.omnidirectional;
	auto &meshSamples = fieldCache.samples;
	static std::vector<RemasterSurfaceMesh::Cell> mesh;
	const float *renderHeightField = nullptr;
	mesh.clear();
	if (lighting && lightingView!=RemasterLightingView::HeightOffsets && lightingView!=RemasterLightingView::NormalOffsets && frame.schemaVersion >= 5)
	{
		fieldCache.update(frame, useScene, std::getenv("S9X_REMASTER_FULL_FIELDS") != nullptr);
		trace.selected=fieldCache.selectedPixels; trace.updated=fieldCache.updatedPixels; trace.resolved=fieldCache.resolvedInstances;
		RemasterLightingTrace::Scope meshTimer(&trace,RemasterLightingTrace::Mesh);
		const auto meshStarted = std::chrono::steady_clock::now();
		// renderMutex serializes cache access. Compare effective inputs even for
		// moving backgrounds; no game-specific static-tile assumptions are needed.
		static RemasterSurfaceMesh::Cache meshCache;
		mesh = std::getenv("S9X_REMASTER_FULL_MESH") ?
			RemasterSurfaceMesh::build(frame.width, frame.height, meshSamples, frame.lightingCoordinateScale / 255.0f) :
			meshCache.update(frame.width, frame.height, meshSamples, frame.lightingCoordinateScale / 255.0f,fieldCache.shiftX,fieldCache.shiftY);
		RemasterLightingTrace::traffic(RemasterLightingTrace::Mesh,meshSamples.size()*sizeof(RemasterSurfaceMesh::Sample)*2,mesh.size()*sizeof(RemasterSurfaceMesh::Cell));
        meshTimer.stop();
		RemasterLightingTrace::Scope meshCopyTimer(&trace,RemasterLightingTrace::MeshCopy);
		for (size_t i = 0; i < mesh.size(); i++)
		{
			mesh[i].emissionDepth = emissionDepths[i];
			mesh[i].emissionOmnidirectional = emissionOmnidirectional[i];
		}
		meshCopyTimer.stop();
		RemasterLightingTrace::Scope normalsTimer(&trace,RemasterLightingTrace::Normals);
		if (fieldCache.reconstructedSlopes) {
			reconstructedHeightField = heightField;
			for (size_t i = 0; i < mesh.size(); ++i)
				if (meshSamples[i].scalarAdjustment != 0)
					reconstructedHeightField[i*2] = meshSamples[i].meshHeight() / frame.lightingCoordinateScale;
			renderHeightField = reconstructedHeightField.data();
		}
		for (size_t i = 0; i < mesh.size(); i++)
		{
			surfaceField[i*4] = meshSamples[i].meshHeight();
			const auto &visible = fieldCache.channelSources[i].visible;
			if (!authoredNormals[i] && visible.instanceId && visible.tilePixel<64 &&
				(visible.owner>>24)==uint32_t(RemasterSourceType::Object)) {
				// Sprite relief still casts shadows; only its shading normal falls
				// back to +Z. Do not use the height mesh's silhouette/edge slope.
				surfaceField[i*4+1]=surfaceField[i*4+2]=0;surfaceField[i*4+3]=1;
			} else if (!authoredNormals[i]) std::copy(mesh[i].normal, mesh[i].normal + 3, surfaceField.begin() + i * 4 + 1);
		}
		meshMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - meshStarted).count();
	}
	if (panelMetrics)
	{
		RemasterState &state = S9xRemasterState();
		std::lock_guard<std::mutex> metricsLock(state.performanceMetricsMutex);
		state.performanceMetrics.lightingFieldMs =
			std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - fieldPreparationStarted).count();
		state.performanceMetrics.lightingFieldWaitMs =
			std::chrono::duration<double, std::milli>(fieldWorkStarted - fieldPreparationStarted).count();
		state.performanceMetrics.lightingMeshMs = meshMs;
	}
	// Snapshot on the live producer, before crossing the asynchronous presentation
	// boundary. Offline replays must not borrow unrelated live emulator messages.
	const auto notification = displayLiveMessages && Settings.AutoDisplayMessages ?
		RemasterNotificationPixels(GFX.InfoString, frame.width, frame.height, Settings.DisplayColor,
			Settings.DisplayPressedKeys, Settings.ShowOverscan) : std::vector<uint8_t>();
	fieldTimer.stop();
	RemasterLightingTrace::Scope setupTimer(&trace,RemasterLightingTrace::Setup);
	if(lighting && lightingView==RemasterLightingView::HeightOffsets)
		S9xRemasterPlacementOffsetField(frame,useScene,placementOffsetField);
	std::vector<uint16_t> normalOffsetColors;
	const bool normalOffsets=lighting && lightingView==RemasterLightingView::NormalOffsets;
	if(normalOffsets) {
		normalOffsetColors.assign(frame.mainPixels.size(),uint16_t(7<<10|9));
		for(size_t k=0;k<normalOffsetColors.size();k++) {
			const auto p=S9xRemasterSelectVisibleOccurrence(frame,k,useScene,true);
			if(!S9xRemasterSavedPlacementApplicable(frame,p.instanceId) || (frame.mainPixels[k].owner&0xffff0000u)==0x02020000u)continue;
			const auto &i=frame.tileInstances[p.instanceId-1];
			const auto n=i.terrainOffset.normalAt(S9xRemasterTerrainPixel(p.tilePixel,i.hFlip,i.vFlip));
			unsigned c[3];for(unsigned j=0;j<3;j++)c[j]=unsigned(std::lround(std::max(0.f,std::min(1.f,(n[j]+1)*.5f))*31));
			normalOffsetColors[k]=uint16_t(c[0]<<10|c[1]<<5|c[2]);
		}
	}
	return S9xPutImageMetal(static_cast<int>(frame.width), static_cast<int>(frame.height),
		normalOffsets?normalOffsetColors.data():useScene ? sceneColors.data() : frame.originalRgb555.data(), frame.width, owners.data(), frame.width,
		highlights.empty() ? nullptr : highlights.data(), frame.width, debugMode,
		lightingField.data(), emissionField.data(), lightingView==RemasterLightingView::HeightOffsets ? placementOffsetField.data() :
			renderHeightField ? renderHeightField : heightField.data(), surfaceField.data(), participationField.data(),
		oppositeFacingField.data(), reflectanceField.data(), nullptr,
		lighting && !normalOffsets && !meshView && frame.schemaVersion >= 5,
		lightingView, frame.indirectBounceCount, frame.indirectRoughness, frame.originalSceneContribution,
		frame.heightPreviewMultiplier, frame.reflectanceBoost, frame.samplesPerFrame, &frame.cameraDirection,
		resourceSlot, !asynchronous, &mesh, &frame, &meshSamples, &notification,
		useScene==!frame.scenePixels.empty()?&fieldCache.channelSources:nullptr,
		lightingView==RemasterLightingView::Normal ? fieldCache.visibleNormalDebug.data() : nullptr);
}

void SetLiveRemasterPresentation (bool enabled, RemasterLightingView lightingView)
{
	std::lock_guard<std::recursive_mutex> lock(renderMutex);
	liveRemasterLightingView.store(lightingView, std::memory_order_relaxed);
	liveRemasterPresentationEnabled.store(enabled, std::memory_order_relaxed);
	S9xRemasterSetLiveFramesEnabled(enabled);
}

void SetRemasterHeightPreviewRange (int32_t minimum, int32_t maximum)
{
	if (!S9xRemasterHeightPreviewRangeValid(minimum, maximum)) return;
	remasterHeightPreviewRange.store((uint64_t(uint32_t(maximum)) << 32) | uint32_t(minimum), std::memory_order_relaxed);
}

static void InitializeRemasterMetalPipelines(id<MTLLibrary>, MTLPixelFormat);
static void S9xInitMetal (void)
{
	std::lock_guard<std::recursive_mutex> lock(renderMutex);
	if (metalCommandQueue)
		S9xDeinitMetal();
	presentationCallbackGate = std::make_shared<RemasterPresentationCallbackGate>();
    glScreenW = glScreenBounds.size.width;
    glScreenH = glScreenBounds.size.height;

    metalLayer = (CAMetalLayer *)s9xView.layer;
	layerDelegate = [MetalLayerDelegate new];
	metalLayer.delegate = layerDelegate;
	
    metalDevice = s9xView.device;
			
	metalCommandQueue = [metalDevice newCommandQueue];
	
	NSError *error = nil;
	id<MTLLibrary> defaultLibrary = [metalDevice newDefaultLibraryWithBundle:[NSBundle bundleForClass:[S9xEngine class]] error:&error];
	InitializeRemasterMetalPipelines(defaultLibrary, s9xView.colorPixelFormat);
}

static void InitializeRemasterMetalPipelines(id<MTLLibrary> defaultLibrary, MTLPixelFormat format)
{
    remasterPerRayCache.reset();
    remasterPerRayReceiverPipeline = [metalDevice newComputePipelineStateWithFunction:
        [defaultLibrary newFunctionWithName:@"prvUpdateReceivers"] error:nil];
    remasterPerRaySamplePipeline = [metalDevice newComputePipelineStateWithFunction:
        [defaultLibrary newFunctionWithName:@"prvUpdateSamples"] error:nil];
    remasterPerRayGroupPipeline = [metalDevice newComputePipelineStateWithFunction:
        [defaultLibrary newFunctionWithName:@"prvGroups"] error:nil];
    remasterPerRayChunkPipeline = [metalDevice newComputePipelineStateWithFunction:
        [defaultLibrary newFunctionWithName:@"prvChunkGroups"] error:nil];
	NSError *error = nil;

	MTLRenderPipelineDescriptor *pipelineDescriptor = [MTLRenderPipelineDescriptor new];
	pipelineDescriptor.label = @"Snes9x Pipeline";
	pipelineDescriptor.vertexFunction = [defaultLibrary newFunctionWithName:@"vertexShader"];
	pipelineDescriptor.colorAttachments[0].pixelFormat = format;
	pipelineDescriptor.fragmentFunction = [defaultLibrary newFunctionWithName:@"fragmentShader"];
	
	metalPipelineState = [metalDevice newRenderPipelineStateWithDescriptor:pipelineDescriptor error:&error];
	id<MTLFunction> lightingFunction = [defaultLibrary newFunctionWithName:@"remasterDirectLighting"];
	remasterLightingPipelineState = [metalDevice newComputePipelineStateWithFunction:lightingFunction error:&error];
	remasterPlacementOffsetsPipelineState = [metalDevice newComputePipelineStateWithFunction:[defaultLibrary newFunctionWithName:@"remasterPlacementOffsets"] error:&error];
	remasterNormalsDebugPipelineState = [metalDevice newComputePipelineStateWithFunction:[defaultLibrary newFunctionWithName:@"remasterNormalsDebug"] error:&error];
	id<MTLFunction> visibilityBlocksFunction = [defaultLibrary newFunctionWithName:@"remasterBuildVisibilityBlocks"];
	remasterVisibilityBlocksPipelineState = [metalDevice newComputePipelineStateWithFunction:visibilityBlocksFunction error:&error];
	MTLFunctionConstantValues *referenceConstants = [MTLFunctionConstantValues new];
	bool unpreparedDirect = false;
	[referenceConstants setConstantValue:&unpreparedDirect type:MTLDataTypeBool atIndex:0];
	id<MTLFunction> indirectFunction = [defaultLibrary newFunctionWithName:@"remasterIndirectBounce" constantValues:referenceConstants error:&error];
	remasterIndirectPipelineState = [metalDevice newComputePipelineStateWithFunction:indirectFunction error:&error];
	remasterPrepareDirectPipelineState = [metalDevice newComputePipelineStateWithFunction:
		[defaultLibrary newFunctionWithName:@"remasterPrepareDirectSamples"] error:&error];
	MTLFunctionConstantValues *directConstants = [MTLFunctionConstantValues new];
	bool preparedDirect = true;
	[directConstants setConstantValue:&preparedDirect type:MTLDataTypeBool atIndex:0];
	bool adaptiveSpheres = !std::getenv("S9X_REMASTER_FULL_SPHERE_SAMPLES");
	[directConstants setConstantValue:&adaptiveSpheres type:MTLDataTypeBool atIndex:4];
	// Hidden representatives also use the exact-visible pipeline. Specialize its
	// depth policy identically; exact visible samples have no negative depth tag.
	bool adaptiveDepth = !std::getenv("S9X_REMASTER_FULL_DEPTH_SAMPLES");
	[directConstants setConstantValue:&adaptiveDepth type:MTLDataTypeBool atIndex:6];
	id<MTLFunction> directTransport = [defaultLibrary newFunctionWithName:@"remasterIndirectBounce"
		constantValues:directConstants error:&error];
	remasterDirectTransportPipelineState = [metalDevice newComputePipelineStateWithFunction:directTransport error:&error];
	remasterSampledDirectPipelineState = [metalDevice newComputePipelineStateWithFunction:
		[defaultLibrary newFunctionWithName:@"remasterSampledDirect"] error:&error];
	remasterHybridDirectPipelineState = [metalDevice newComputePipelineStateWithFunction:
		[defaultLibrary newFunctionWithName:@"remasterHybridDirect"] error:&error];
	remasterDirectionalPipelineState = [metalDevice newComputePipelineStateWithFunction:
		[defaultLibrary newFunctionWithName:@"remasterDirectionalLight"] error:&error];
	[directConstants setConstantValue:&preparedDirect type:MTLDataTypeBool atIndex:1];
	remasterBatchedDirectPipelineState = [metalDevice newComputePipelineStateWithFunction:
		[defaultLibrary newFunctionWithName:@"remasterIndirectBounce" constantValues:directConstants error:&error] error:&error];
	remasterPreparePatchesPipelineState = [metalDevice newComputePipelineStateWithFunction:
		[defaultLibrary newFunctionWithName:@"remasterPrepareEmitterPatches"] error:&error];
	[directConstants setConstantValue:&preparedDirect type:MTLDataTypeBool atIndex:3];
	bool hoistReceiver = !(RemasterBenchmarkActive() && std::getenv("S9X_REMASTER_REFERENCE_RECEIVER_EMISSION"));
	[directConstants setConstantValue:&hoistReceiver type:MTLDataTypeBool atIndex:7];
	remasterClusteredBatchedPipelineState = [metalDevice newComputePipelineStateWithFunction:
		[defaultLibrary newFunctionWithName:@"remasterIndirectBounce" constantValues:directConstants error:&error] error:&error];
	[directConstants setConstantValue:&unpreparedDirect type:MTLDataTypeBool atIndex:1];
	remasterClusteredDirectPipelineState = [metalDevice newComputePipelineStateWithFunction:
		[defaultLibrary newFunctionWithName:@"remasterIndirectBounce" constantValues:directConstants error:&error] error:&error];
	remasterReduceDirectPipelineState = [metalDevice newComputePipelineStateWithFunction:
		[defaultLibrary newFunctionWithName:@"remasterReduceDirectPartials"] error:&error];
	remasterClearIndirectSeedPipelineState = [metalDevice newComputePipelineStateWithFunction:
		[defaultLibrary newFunctionWithName:@"remasterClearIndirectSeed"] error:&error];
	remasterSourcePowerLeavesPipelineState = [metalDevice newComputePipelineStateWithFunction:
		[defaultLibrary newFunctionWithName:@"remasterBuildSourcePowerLeaves"] error:&error];
	remasterSourcePowerReducePipelineState = [metalDevice newComputePipelineStateWithFunction:
		[defaultLibrary newFunctionWithName:@"remasterReduceSourcePower"] error:&error];
	remasterSampledIndirectPipelineState = [metalDevice newComputePipelineStateWithFunction:
		[defaultLibrary newFunctionWithName:@"remasterSampledIndirectBounce" constantValues:referenceConstants error:&error] error:&error];
	[directConstants setConstantValue:&preparedDirect type:MTLDataTypeBool atIndex:2];
	remasterBatchedIndirectPipelineState = [metalDevice newComputePipelineStateWithFunction:
		[defaultLibrary newFunctionWithName:@"remasterSampledIndirectBounce" constantValues:directConstants error:&error] error:&error];
	id<MTLFunction> compositeFunction = [defaultLibrary newFunctionWithName:@"remasterCompositeLighting"];
	remasterCompositePipelineState = [metalDevice newComputePipelineStateWithFunction:compositeFunction error:&error];
	id<MTLFunction> highlightFunction = [defaultLibrary newFunctionWithName:@"remasterSelectedTileHighlight"];
	remasterHighlightPipelineState = [metalDevice newComputePipelineStateWithFunction:highlightFunction error:&error];
	
	if (metalPipelineState == nil)
	{
		NSLog(@"%@",error);
	}
}

static void S9xDeinitMetal (void)
{
	std::lock_guard<std::recursive_mutex> lock(renderMutex);
	debugLastResourceSlot = -1;
	debugLastOutputTexture = nil;
	if (presentationCallbackGate)
	{
		std::lock_guard<std::mutex> callbackLock(presentationCallbackGate->mutex);
		presentationCallbackGate->active = false;
	}
	// No producer can reserve a slot while draining queued presentation and GPU work.
	dispatch_sync(presentationQueue, ^{});
	int acquiredSlots[remasterResourceSlotCount];
	for (size_t i = 0; i < remasterResourceSlotCount; i++)
		acquiredSlots[i] = AcquireRemasterResourceSlot(true);
	for (int slot : acquiredSlots)
	{
		RemasterMetalResources &resources = remasterResources[slot];
		resources.device = nil;
		resources.width = resources.height = 0;
		resources.source = resources.occlusion = resources.emission = resources.heightField = nil;
		resources.savedOffsets = resources.savedOffsetsOutput = nil;
		resources.normalsDebugMask = resources.normalsDebugSurface = resources.normalsDebugOutput = nil;
		resources.participation = resources.oppositeFacing = resources.surface = resources.reflectance = resources.output = nil;
		resources.visibilityBlocks = nil;
		resources.direct = resources.bounce[0] = resources.bounce[1] = nil;
		resources.indirect[0] = resources.indirect[1] = nil;
		resources.directResult = nil;
		resources.sourcePower = nil;
		resources.mesh = nil;
		resources.directSources = resources.directSamples = nil;
		resources.emitterPatches = nil;
		resources.directPartials = nil;
		resources.sourceLeafCount = 0;
	}
	for (int slot : acquiredSlots)
		ReleaseRemasterResourceSlot(slot);
	{
		std::lock_guard<std::mutex> sharedLock(sharedDirectMutex);
		sharedDirectResult.reset(); ++sharedDirectGeneration;
	}
	metalCommandQueue = nil;
	metalDevice = nil;
	metalTexture = nil;
	remasterLightingPipelineState = nil;
	remasterPlacementOffsetsPipelineState = nil;
	remasterNormalsDebugPipelineState = nil;
	remasterVisibilityBlocksPipelineState = nil;
	remasterIndirectPipelineState = nil;
	remasterPrepareDirectPipelineState = nil;
	remasterDirectTransportPipelineState = nil;
	remasterBatchedDirectPipelineState = remasterReduceDirectPipelineState = nil;
	remasterClearIndirectSeedPipelineState = nil;
	remasterSampledDirectPipelineState = nil;
	remasterDirectionalPipelineState = nil;
	remasterPreparePatchesPipelineState = nil;
	remasterClusteredDirectPipelineState = remasterClusteredBatchedPipelineState = nil;
	remasterBatchedIndirectPipelineState = nil;
	remasterSourcePowerLeavesPipelineState = nil;
	remasterSourcePowerReducePipelineState = nil;
	remasterSampledIndirectPipelineState = nil;
	remasterCompositePipelineState = nil;
	remasterHighlightPipelineState = nil;
	metalLayer = nil;
}

void GetGameDisplay (int *w, int *h)
{
	if (w != NULL && h != NULL)
	{
        *w = s9xView.frame.size.width;
		*h = s9xView.frame.size.height;
	}
}

void S9xInitDisplay (int argc, char **argv)
{
    glScreenBounds = s9xView.frame;

	unlimitedCursor = CGPointMake(0.0f, 0.0f);

	imageWidth[0] = imageHeight[0] = 0;
	imageWidth[1] = imageHeight[1] = 0;
	prevBlitWidth = prevBlitHeight = 0;
	whichBuf      = 0;
	textureNum    = 0;

	switch (videoMode)
	{
		case VIDEOMODE_HQ4X:
			nx =  4;
			break;

		case VIDEOMODE_HQ3X:
			nx =  3;
			break;

		case VIDEOMODE_NTSC_C:
		case VIDEOMODE_NTSC_S:
		case VIDEOMODE_NTSC_R:
		case VIDEOMODE_NTSC_M:
			nx = -1;
			break;

		case VIDEOMODE_NTSC_TV_C:
		case VIDEOMODE_NTSC_TV_S:
		case VIDEOMODE_NTSC_TV_R:
		case VIDEOMODE_NTSC_TV_M:
			nx = -2;
			break;

		default:
			nx =  2;
			break;
	}

    S9xInitMetal();

	S9xSetSoundMute(false);
    lastFrame = GetMicroseconds();
}

void S9xDeinitDisplay (void)
{
	S9xSetSoundMute(true);
    S9xDeinitMetal();
}

bool8 S9xInitUpdate (void)
{
	return (true);
}

bool8 S9xDeinitUpdate (int width, int height)
{
	S9xPutImage(width, height);
	return true;
}

bool8 S9xContinueUpdate (int width, int height)
{
	return (true);
}

void S9xPutImage (int width, int height)
{
	for(unsigned int i = 0 ; i < sizeof(watches)/sizeof(*watches) ; i++)
	{
		if(watches[i].on)
		{
			int address = watches[i].address - 0x7E0000;
			const uint8* source;

			if(address < 0x20000)
			{
				source = Memory.RAM + address;
			}
			else if(address < 0x30000)
			{
				source = Memory.SRAM + address - 0x20000;
			}
			else
			{
				source = Memory.FillRAM + address - 0x30000;
			}

			memcpy(&(Cheat.CWatchRAM[address]), source, watches[i].size);
		}
	}

    if (Settings.DisplayFrameRate)
    {
        static int	drawnFrames[60] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
                                        1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
        static int	tableIndex = 0;
        int			frameCalc  = 0;

        drawnFrames[tableIndex] = skipFrames;

        if (Settings.TurboMode)
        {
            drawnFrames[tableIndex] = (drawnFrames[tableIndex] + (macFastForwardRate / 2)) / macFastForwardRate;
            if (drawnFrames[tableIndex] == 0)
                drawnFrames[tableIndex] = 1;
        }

        tableIndex = (tableIndex + 1) % 60;

        for (int i = 0; i < 60; i++)
            frameCalc += drawnFrames[i];

		// avoid dividing by 0
		if (frameCalc == 0)
			frameCalc = 1;
		
        IPPU.DisplayedRenderedFrameCount = (Memory.ROMFramesPerSecond * 60) / frameCalc;
    }
	
	const RemasterFrame *liveFrame = S9xRemasterCompletedFrame();
	if ((S9xRemasterGetDebugMode() == RemasterDebugMode::TileTypes ||
		S9xRemasterGetDebugMode() == RemasterDebugMode::FloorWalls) && liveFrame &&
		S9xRemasterFrameHasPixelData(*liveFrame, static_cast<uint32_t>(width), static_cast<uint32_t>(height)) &&
		DrawRemasterFrame(*liveFrame, S9xRemasterGetDebugMode(), nullptr, false,
			RemasterLightingView::Composite, false, true))
		return;
	if (liveRemasterPresentationEnabled.load(std::memory_order_relaxed) &&
		width == SNES_WIDTH && height > 0 && liveFrame &&
		S9xRemasterFrameHasPixelData(*liveFrame, static_cast<uint32_t>(width), static_cast<uint32_t>(height)) &&
		DrawRemasterFrame(*liveFrame, S9xRemasterGetDebugMode(), nullptr, true,
			liveRemasterLightingView.load(std::memory_order_relaxed), !RemasterBenchmarkDeterministicPresentation(), true))
		return;

	TraceRemasterStairPresentation("stock_fallback", width, height, -1, liveFrame ? liveFrame->lights.size() : 0);
#if S9X_REMASTER_PROFILING
	// Preserve producing-frame lineage even with GI disabled or a stock fallback.
	auto stockTrace = RemasterLiveTrace::refreshFrame();
	RemasterLightingTrace::Scope stockSetup(&stockTrace, RemasterLightingTrace::Setup);
#endif
	S9xPutImageMetal(width, height, GFX.Screen, GFX.RealPPL, S9xRemasterMainOwners(), GFX.RealPPL,
		nullptr, 0, S9xRemasterGetDebugMode());
}


static bool S9xPutImageMetal (int width, int height, const uint16 *buffer16, size_t pitch,
	const uint32_t *owners, size_t ownerPitch, const uint8_t *highlights, size_t highlightPitch,
	RemasterDebugMode debugMode, const uint8_t *occlusion, const uint8_t *emission, const float *heightField,
	const float *surfaceField, const uint8_t *participation, const uint8_t *oppositeFacing,
	const float *reflectance, const std::vector<RemasterGpuLight> *lights, bool lighting,
	RemasterLightingView lightingView, uint8_t indirectBounceCount, float indirectRoughness,
	float originalSceneContribution, float heightPreviewMultiplier, float reflectanceBoost,
	uint8_t samplesPerFrame,
	const std::array<float, 3> *cameraDirection, int resourceSlot, bool waitForCompletion,
	const std::vector<RemasterSurfaceMesh::Cell> *mesh, const RemasterFrame *frame,
	const std::vector<RemasterSurfaceMesh::Sample> *meshSamples,
	const std::vector<uint8_t> *notification,
	const std::vector<RemasterVisibleChannelSelection> *selectedChannels,
	const uint8_t *visibleNormalDebug)
{
	RemasterResourceSlotGuard resourceGuard(resourceSlot);
	auto *trace=RemasterLightingTrace::current();
	std::lock_guard<std::recursive_mutex> lock(renderMutex);
	const bool panelMetrics = S9xRemasterPerformanceMetricsEnabled() || std::getenv("S9X_REMASTER_FRAME_METRICS");
	const auto lightingPreparationStarted = std::chrono::steady_clock::now();
	double directEncodeMs = 0.0;
	double indirectEncodeMs = 0.0;
	double compositeEncodeMs = 0.0;
	uint32_t frameEmitterCount = 0, frameDirectSampleCount = 0;
	uint32_t frameSphereCount = 0, frameSphereSampleCount = 0, frameDirectBatchSize = 0;
	uint32_t frameDepthEmitterCount = 0;
	uint32_t framePatchCount = 0;
	uint64_t frameEmitterSignature = 14695981039346656037ull;
	double sourceBuildMs = 0;
	static uint8 *buffer = nil;
	static size_t buffer_size = 0;
	if (width <= 0 || height <= 0 || !buffer16 || pitch < static_cast<size_t>(width) ||
		!metalLayer || !metalDevice || !metalCommandQueue || !metalPipelineState ||
		(!waitForCompletion && resourceSlot < 0))
		return false;
	vector_float3 normalizedCameraDirection = cameraDirection ? vector_float3{ (*cameraDirection)[0], (*cameraDirection)[1],
		(*cameraDirection)[2] } : vector_float3{ 0.0f, 0.0f, -1.0f };
	normalizedCameraDirection = simd_normalize(normalizedCameraDirection);
	const size_t requiredSize = static_cast<size_t>(width) * height * 4;
	const std::vector<RemasterTileRole> tileRoles = debugMode == RemasterDebugMode::TileTypes && frame ?
		S9xRemasterTileTypeOverlayRoles(*frame) : std::vector<RemasterTileRole>();

	if (buffer_size != requiredSize)
	{
		uint8 *newBuffer = (uint8 *)realloc(buffer, requiredSize);
		if (!newBuffer)
			return false;
		buffer = newBuffer;
		buffer_size = requiredSize;
	}

	for (int y = 0; y < height; y++)
	{
		for (int x = 0; x < width; x++)
		{
			uint16 pixel = buffer16[y * pitch + x];
			unsigned int red = (pixel & FIRST_COLOR_MASK_RGB555) >> 10;
			unsigned int green = (pixel & SECOND_COLOR_MASK_RGB555) >> 5;
			unsigned int blue = (pixel & THIRD_COLOR_MASK_RGB555);

			red = ( red * 527 + 23 ) >> 6;
			green = ( green * 527 + 23 ) >> 6;
			blue = ( blue * 527 + 23 ) >> 6;

			if (debugMode == RemasterDebugMode::TileTypes)
			{
				if (frame) S9xRemasterTintTileTypePixel(*frame, tileRoles, y * width + x, red, green, blue);
			}
			else if (debugMode != RemasterDebugMode::Original && debugMode != RemasterDebugMode::FloorWalls)
			{
				uint32 owner = owners && ownerPitch >= static_cast<size_t>(width) ?
					owners[y * ownerPitch + x] : REMASTER_OWNER_UNSUPPORTED;
				unsigned int debugRed, debugGreen, debugBlue;
				if (owner == REMASTER_OWNER_UNSUPPORTED)
				{
					debugRed = 255;
					debugGreen = 0;
					debugBlue = 255;
				}
				else if (owner == REMASTER_OWNER_FORCED_BLANK)
				{
					debugRed = debugGreen = debugBlue = 32;
				}
				else
				{
					uint32 hash = owner * 0x9e3779b1u;
					hash ^= hash >> 16;
					debugRed = 48 + (hash & 0xcf);
					debugGreen = 48 + ((hash >> 8) & 0xcf);
					debugBlue = 48 + ((hash >> 16) & 0xcf);
				}

				if (debugMode == RemasterDebugMode::Overlay)
				{
					red = (red + debugRed) >> 1;
					green = (green + debugGreen) >> 1;
					blue = (blue + debugBlue) >> 1;
				}
				else
				{
					red = debugRed;
					green = debugGreen;
					blue = debugBlue;
				}
			}

			int offset = (y * width + x) * 4;
			buffer[offset++] = (uint8)red;
			buffer[offset++] = (uint8)green;
			buffer[offset++] = (uint8)blue;
			buffer[offset] = 0xFF;
		}
	}
	
	const bool meshView = lightingView == RemasterLightingView::Mesh && frame && mesh && !mesh->empty();
	const int diagramScale = (debugMode == RemasterDebugMode::FloorWalls && frame) || meshView ? 4 : 1;
	std::vector<uint8_t> diagram;
	if (meshView)
	{
		// Use the exact generated patches supplied to transport, including their
		// geometric normals/closure, not the separately authored shading normals.
		std::vector<RemasterSurfaceMesh::Sample> samples(mesh->size());
		for (size_t i = 0; i < samples.size(); i++)
		{
			samples[i].height = surfaceField[i*4];
			samples[i].known = meshSamples && i < meshSamples->size() ? (*meshSamples)[i].known :
				heightField[i*2+1] != 0 && participation[i*2] != 0;
			samples[i].coverage = occlusion[i*2]/255.f;
			samples[i].fallbackGround = meshSamples && i < meshSamples->size() && (*meshSamples)[i].fallbackGround;
		}
		diagram = RemasterSurfaceMesh::debugView(width, height, buffer, samples, *mesh, diagramScale);
	}
	else if (diagramScale > 1) diagram = S9xRemasterDrawRoomDebugView(*frame, buffer, diagramScale);
	const int sourceWidth = width * diagramScale, sourceHeight = height * diagramScale;
	CGSize layerSize = metalLayer.bounds.size;
	
	@autoreleasepool {
		RemasterBenchmarkGpuCapture gpuCapture(metalCommandQueue);
		bool wroteDirectSnapshot = false;
		bool publishDirectResult = false;
		RemasterPerRayDispatch perRayDispatch;
		std::shared_ptr<RemasterSharedDirectResult> pendingSharedDirect;
		RemasterGpuStageCounters stageCounters(metalDevice);
		const MTLSize transportThreads = RemasterTransportThreads();
		RemasterMetalResources *resources = resourceSlot >= 0 ? &remasterResources[resourceSlot] : nullptr;
		const bool hadDirectResult = resources && resources->directResultValid.exchange(false);
		if (RemasterBenchmarkActive() && lighting) benchmarkLastResourceSlot = resourceSlot;
		id<MTLTexture> sourceTexture = resources ? resources->source : metalTexture;
		if (!sourceTexture || (resources && resources->device != metalDevice) ||
			sourceTexture.width != static_cast<NSUInteger>(sourceWidth) ||
			sourceTexture.height != static_cast<NSUInteger>(sourceHeight))
		{
			MTLTextureDescriptor *textureDescriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
				width:sourceWidth height:sourceHeight mipmapped:NO];
			if(trace)trace->allocations++;
			sourceTexture = [metalDevice newTextureWithDescriptor:textureDescriptor];
			if (resources)
				resources->source = sourceTexture;
			else
				metalTexture = sourceTexture;
		}
		
		[sourceTexture replaceRegion:MTLRegionMake2D(0, 0, sourceWidth, sourceHeight) mipmapLevel:0
			withBytes:diagram.empty() ? buffer : diagram.data() bytesPerRow:sourceWidth * 4];
		if(trace)trace->uploadBytes+=size_t(sourceWidth)*sourceHeight*4;
		
		float vWidth = layerSize.width / 2.0;
		float vHeight = layerSize.height / 2.0;
		
		const std::array<MetalVertex, 6> verticies = {{
			// Pixel positions, Texture coordinates
			{ {  vWidth,  -vHeight },  { 1.f, 1.f } },
			{ { -vWidth,  -vHeight },  { 0.f, 1.f } },
			{ { -vWidth,   vHeight },  { 0.f, 0.f } },
			
			{ {  vWidth,  -vHeight },  { 1.f, 1.f } },
			{ { -vWidth,   vHeight },  { 0.f, 0.f } },
			{ {  vWidth,   vHeight },  { 1.f, 0.f } },
		}};
		
		id<MTLCommandBuffer> commandBuffer = [metalCommandQueue commandBuffer];
		if (!commandBuffer)
			return false;
		commandBuffer.label = @"Snes9x command buffer";
		id<MTLTexture> presentationTexture = sourceTexture;
		const bool measureGi = std::getenv("S9X_REMASTER_GI_METRICS") != nullptr;
		id<MTLTexture> diagnosticDirectTexture = nil;
		id<MTLTexture> diagnosticBounceTextures[16] = {};
		id<MTLTexture> diagnosticIndirectTextures[16] = {};
		id<MTLTexture> diagnosticStageTextures[3] = {};
		uint32_t diagnosticBounceCount = 0;
		if(lighting && lightingView==RemasterLightingView::HeightOffsets && heightField && resources) {
			if(!remasterPlacementOffsetsPipelineState)return false;
			if(!resources->savedOffsets || resources->savedOffsets.width!=NSUInteger(width) || resources->savedOffsets.height!=NSUInteger(height)) {
				resources->savedOffsets=[metalDevice newTextureWithDescriptor:[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRG32Float width:width height:height mipmapped:NO]];
			}
			if(!resources->savedOffsetsOutput || resources->savedOffsetsOutput.width!=NSUInteger(width) || resources->savedOffsetsOutput.height!=NSUInteger(height)) {
				auto d=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:width height:height mipmapped:NO];
				d.usage=MTLTextureUsageShaderRead|MTLTextureUsageShaderWrite;
				resources->savedOffsetsOutput=[metalDevice newTextureWithDescriptor:d];
			}
			// Separate view-only textures leave normal Height/GI cache snapshots intact.
			[resources->savedOffsets replaceRegion:MTLRegionMake2D(0,0,width,height) mipmapLevel:0 withBytes:heightField bytesPerRow:width*2*sizeof(float)];
			id<MTLComputeCommandEncoder> e=[commandBuffer computeCommandEncoder];
			[e setComputePipelineState:remasterPlacementOffsetsPipelineState];
			[e setTexture:resources->savedOffsets atIndex:0]; [e setTexture:resources->savedOffsetsOutput atIndex:1];
			[e dispatchThreads:MTLSizeMake(width,height,1) threadsPerThreadgroup:MTLSizeMake(8,8,1)]; [e endEncoding];
			presentationTexture=resources->savedOffsetsOutput;
		}
		else if (lighting && lightingView==RemasterLightingView::Normal && visibleNormalDebug && resources) {
			if (!remasterNormalsDebugPipelineState) return false;
			auto &mask=resources->normalsDebugMask;
			auto &surface=resources->normalsDebugSurface;
			auto &output=resources->normalsDebugOutput;
			if (!mask || !surface || !output || mask.width!=NSUInteger(width) || mask.height!=NSUInteger(height) || mask.device!=metalDevice) {
				auto texture=[&](MTLPixelFormat format, MTLTextureUsage usage) {
					auto d=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format width:width height:height mipmapped:NO];
					d.usage=usage;return [metalDevice newTextureWithDescriptor:d];
				};
				mask=texture(MTLPixelFormatR8Uint, MTLTextureUsageShaderRead);
				surface=texture(MTLPixelFormatRGBA32Float, MTLTextureUsageShaderRead);
				output=texture(MTLPixelFormatRGBA8Unorm, MTLTextureUsageShaderRead|MTLTextureUsageShaderWrite);
			}
			if (!mask || !surface || !output) return false;
			const auto region=MTLRegionMake2D(0,0,width,height);
			[mask replaceRegion:region mipmapLevel:0 withBytes:visibleNormalDebug bytesPerRow:width];
			[surface replaceRegion:region mipmapLevel:0 withBytes:surfaceField bytesPerRow:width*4*sizeof(float)];
			if (trace) trace->uploadBytes+=size_t(width)*height*(1+4*sizeof(float));
			id<MTLComputeCommandEncoder> e=[commandBuffer computeCommandEncoder];
			if (!e) return false;
			[e setComputePipelineState:remasterNormalsDebugPipelineState];
			[e setTexture:sourceTexture atIndex:0];[e setTexture:surface atIndex:1];
			[e setTexture:mask atIndex:2];[e setTexture:output atIndex:3];
			[e dispatchThreads:MTLSizeMake(width,height,1) threadsPerThreadgroup:MTLSizeMake(8,8,1)];[e endEncoding];
			presentationTexture=output;
		}
		else if (lighting && occlusion && emission && heightField && surfaceField && participation && oppositeFacing && reflectance && remasterLightingPipelineState &&
			remasterVisibilityBlocksPipelineState && remasterIndirectPipelineState && remasterPrepareDirectPipelineState && remasterDirectTransportPipelineState &&
			remasterBatchedDirectPipelineState && remasterBatchedIndirectPipelineState && remasterReduceDirectPipelineState && remasterSourcePowerLeavesPipelineState &&
			remasterSourcePowerReducePipelineState && remasterSampledIndirectPipelineState &&
			remasterCompositePipelineState)
		{
			if (!resources)
				return false;
			const bool rebuildTextures = !resources->visibilityBlocks || resources->device != metalDevice ||
				resources->width != static_cast<NSUInteger>(width) ||
				resources->height != static_cast<NSUInteger>(height);
			if (rebuildTextures)
			{
				std::lock_guard<std::mutex> sharedLock(sharedDirectMutex);
				sharedDirectResult.reset();
				++sharedDirectGeneration;
				if(trace) trace->allocations+=18;
				resources->fieldUploads = {};
				resources->shiftSpare={};resources->meshSpare=nil;resources->shiftStaging=nil;
				resources->directResultKey.clear();
				resources->directSources = resources->directSamples = nil;
				resources->emitterPatches = nil;
				resources->directPartials = nil;
				resources->sceneLights = nil;
				resources->sceneLightUploads = {};
				resources->device = metalDevice;
				resources->width = width;
				resources->height = height;
				resources->sourceLeafCount = 1;
				while (resources->sourceLeafCount < static_cast<uint32_t>(width * height))
					resources->sourceLeafCount *= 2;
				resources->sourcePower = [metalDevice newBufferWithLength:
					static_cast<NSUInteger>(resources->sourceLeafCount) * 2 * sizeof(float)
					options:MTLResourceStorageModePrivate];
				resources->mesh = [metalDevice newBufferWithLength:static_cast<NSUInteger>(width * height) * sizeof(RemasterSurfaceMesh::Cell)
					options:MTLResourceStorageModeShared];
				MTLTextureDescriptor *fieldDescriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRG8Unorm
					width:width height:height mipmapped:NO];
				resources->occlusion = [metalDevice newTextureWithDescriptor:fieldDescriptor];
				MTLTextureDescriptor *heightDescriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRG32Float
					width:width height:height mipmapped:NO];
				resources->heightField = [metalDevice newTextureWithDescriptor:heightDescriptor];
				resources->participation = [metalDevice newTextureWithDescriptor:fieldDescriptor];
				MTLTextureDescriptor *emissionDescriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
					width:width height:height mipmapped:NO];
				resources->emission = [metalDevice newTextureWithDescriptor:emissionDescriptor];
				MTLTextureDescriptor *maskDescriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Unorm
					width:width height:height mipmapped:NO];
				resources->oppositeFacing = [metalDevice newTextureWithDescriptor:maskDescriptor];
				MTLTextureDescriptor *surfaceDescriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA32Float
					width:width height:height mipmapped:NO];
				resources->surface = [metalDevice newTextureWithDescriptor:surfaceDescriptor];
				resources->reflectance = [metalDevice newTextureWithDescriptor:surfaceDescriptor];
				// Per-pixel finite-mesh bounds/center/coverage, followed by 4x4 envelopes.
				MTLTextureDescriptor *visibilityBlocksDescriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA32Float
					width:width height:height + (height + 3) / 4 mipmapped:NO];
				visibilityBlocksDescriptor.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
				resources->visibilityBlocks = [metalDevice newTextureWithDescriptor:visibilityBlocksDescriptor];
				MTLTextureDescriptor *outputDescriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
					width:width height:height mipmapped:NO];
				outputDescriptor.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
				resources->output = [metalDevice newTextureWithDescriptor:outputDescriptor];
				MTLTextureDescriptor *radianceDescriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float
					width:width height:height mipmapped:NO];
				radianceDescriptor.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
				resources->direct = [metalDevice newTextureWithDescriptor:radianceDescriptor];
				resources->directResult = [metalDevice newTextureWithDescriptor:radianceDescriptor];
				for (size_t i = 0; i < 2; i++)
				{
					resources->bounce[i] = [metalDevice newTextureWithDescriptor:radianceDescriptor];
					resources->indirect[i] = [metalDevice newTextureWithDescriptor:radianceDescriptor];
				}
				if(RemasterLightingFieldCache::shiftEnabled() && std::getenv("S9X_REMASTER_SHIFT_UPLOAD_SPANS") && !strcmp(std::getenv("S9X_REMASTER_SHIFT_UPLOAD_SPANS"),"1")) {
					id<MTLTexture> textures[]={resources->occlusion,resources->emission,resources->heightField,resources->participation,resources->oppositeFacing,resources->surface,resources->reflectance};
					for(size_t i=0;i<7;++i)resources->shiftSpare[i]=[metalDevice newTextureWithDescriptor:[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:textures[i].pixelFormat width:width height:height mipmapped:NO]];
					resources->meshSpare=[metalDevice newBufferWithLength:size_t(width)*height*sizeof(RemasterSurfaceMesh::Cell) options:MTLResourceStorageModeShared];
					// Slot retirement fences this reusable arena. Capacity covers worst-case
					// spans; only actual changed bytes are ever written into it.
					resources->shiftStaging=[metalDevice newBufferWithLength:size_t(height)*(size_t(width)*97+8*256) options:MTLResourceStorageModeShared];
					if(trace)trace->allocations+=9;
				}
			}
			id<MTLTexture> occlusionTexture = resources->occlusion;
			int gpuDx=0,gpuDy=0;
			if(frame && RemasterLightingFieldCache::shiftEnabled() && frame->shiftFieldsValid && resources->shiftValid && !rebuildTextures &&
				resources->shiftRoom==frame->lightingTrace.room && resources->shiftPlane==frame->lightingTrace.plane && resources->shiftMode==frame->shiftMode) {
				gpuDx=int16_t(uint16_t(frame->shiftScrollX[0]-resources->shiftX[0]));gpuDy=int16_t(uint16_t(frame->shiftScrollY[0]-resources->shiftY[0]));
				if(gpuDx!=int16_t(uint16_t(frame->shiftScrollX[1]-resources->shiftX[1])) || gpuDy!=int16_t(uint16_t(frame->shiftScrollY[1]-resources->shiftY[1])) ||
					std::abs(gpuDx)>=width || std::abs(gpuDy)>=height)gpuDx=gpuDy=0;
			}
			if(frame) {resources->shiftValid=frame->shiftFieldsValid;resources->shiftX=frame->shiftScrollX;resources->shiftY=frame->shiftScrollY;
				resources->shiftRoom=frame->lightingTrace.room;resources->shiftPlane=frame->lightingTrace.plane;resources->shiftMode=frame->shiftMode;}
			// Per-slot delta, not last CPU frame delta: slots can lag several frames.
			id<MTLBlitCommandEncoder> shiftBlit=nil;
			size_t stagingUsed=0;
			if((gpuDx || gpuDy) && resources->shiftStaging && std::getenv("S9X_REMASTER_SHIFT_UPLOAD_SPANS") && !strcmp(std::getenv("S9X_REMASTER_SHIFT_UPLOAD_SPANS"),"1")) {
				shiftBlit=[commandBuffer blitCommandEncoder];
				auto shiftTexture=[&](id<MTLTexture> old,size_t index) {
					id<MTLTexture> next=resources->shiftSpare[index];resources->shiftSpare[index]=old;
					[shiftBlit copyFromTexture:old sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(std::max(0,gpuDx),std::max(0,gpuDy),0)
						sourceSize:MTLSizeMake(width-std::abs(gpuDx),height-std::abs(gpuDy),1) toTexture:next destinationSlice:0 destinationLevel:0
						destinationOrigin:MTLOriginMake(std::max(0,-gpuDx),std::max(0,-gpuDy),0)];return next;
				};
				resources->occlusion=shiftTexture(resources->occlusion,0);resources->emission=shiftTexture(resources->emission,1);
				resources->heightField=shiftTexture(resources->heightField,2);resources->participation=shiftTexture(resources->participation,3);
				resources->oppositeFacing=shiftTexture(resources->oppositeFacing,4);resources->surface=shiftTexture(resources->surface,5);resources->reflectance=shiftTexture(resources->reflectance,6);
				occlusionTexture=resources->occlusion;
			}
			auto uploadField = [&](size_t index, id<MTLTexture> texture, const void *data, size_t stride) {
				RemasterLightingTrace::Scope uploadTimer(trace,RemasterLightingTrace::Upload);
				if((gpuDx || gpuDy) && !shiftBlit) {
					auto &previous=resources->fieldUploads[index];const auto *bytes=static_cast<const uint8_t*>(data);
					bool changed=previous.previous.size()!=stride*height || memcmp(previous.previous.data(),bytes,stride*height);
					if(changed){[texture replaceRegion:MTLRegionMake2D(0,0,width,height) mipmapLevel:0 withBytes:data bytesPerRow:stride];
						previous.previous.assign(bytes,bytes+stride*height);previous.rowBytes=stride;if(trace)trace->uploadBytes+=stride*height;}
					return changed;
				}
				if(shiftBlit) {
					const size_t pixel=stride/width;
					return resources->fieldUploads[index].updateShift(data,stride,height,pixel,gpuDx,gpuDy,[&](size_t x,size_t y,size_t n) {
						stagingUsed=(stagingUsed+255)&~size_t(255);const size_t offset=stagingUsed,bytes=n*pixel;
						memcpy((uint8_t*)resources->shiftStaging.contents+offset,(const uint8_t*)data+y*stride+x*pixel,bytes);stagingUsed+=bytes;
						if(trace)trace->uploadBytes+=bytes; // actual CPU staging writes, not overlap blits
						[shiftBlit copyFromBuffer:resources->shiftStaging sourceOffset:offset sourceBytesPerRow:(bytes+255)&~size_t(255) sourceBytesPerImage:0
							sourceSize:MTLSizeMake(n,1,1) toTexture:texture destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(x,y,0)];
					});
				}
				return resources->fieldUploads[index].update(data, stride, height, [&](size_t y, size_t rows) {
					if(trace) trace->uploadBytes+=rows*stride;
					[texture replaceRegion:MTLRegionMake2D(0, y, width, rows) mipmapLevel:0
						withBytes:static_cast<const uint8_t *>(data)+y*stride bytesPerRow:stride];
				});
			};
			bool visibilityDirty = uploadField(0, occlusionTexture, occlusion, width*2);
			id<MTLTexture> emissionTexture = resources->emission;
			bool directFieldsDirty = uploadField(1, emissionTexture, emission, width*4);
			id<MTLTexture> heightTexture = resources->heightField;
			visibilityDirty |= uploadField(2, heightTexture, heightField, width*2*sizeof(float));
			id<MTLTexture> participationTexture = resources->participation;
			directFieldsDirty |= uploadField(3, participationTexture, participation, width*2);
			id<MTLTexture> oppositeFacingTexture = resources->oppositeFacing;
			directFieldsDirty |= uploadField(4, oppositeFacingTexture, oppositeFacing, width);
			id<MTLTexture> surfaceTexture = resources->surface;
			visibilityDirty |= uploadField(5, surfaceTexture, surfaceField, width*sizeof(float)*4);
			id<MTLTexture> reflectanceTexture = resources->reflectance;
			directFieldsDirty |= uploadField(6, reflectanceTexture, reflectance, width*sizeof(float)*4);
			id<MTLTexture> visibilityBlocksTexture = resources->visibilityBlocks;
			if (!resources->mesh || !mesh || mesh->size() != static_cast<size_t>(width * height)) return false;
			if(shiftBlit) {
				const size_t pixel=sizeof(RemasterSurfaceMesh::Cell),stride=width*pixel;
				id<MTLBuffer> next=resources->meshSpare;
				if(gpuDx==0) [shiftBlit copyFromBuffer:resources->mesh sourceOffset:std::max(0,gpuDy)*stride
					toBuffer:next destinationOffset:std::max(0,-gpuDy)*stride size:(height-std::abs(gpuDy))*stride];
				else for(int y=std::max(0,-gpuDy);y<height-std::max(0,gpuDy);++y)
					[shiftBlit copyFromBuffer:resources->mesh sourceOffset:(y+gpuDy)*stride+std::max(0,gpuDx)*pixel
						toBuffer:next destinationOffset:y*stride+std::max(0,-gpuDx)*pixel size:(width-std::abs(gpuDx))*pixel];
				visibilityDirty |= resources->fieldUploads[7].updateShift(mesh->data(),stride,height,pixel,gpuDx,gpuDy,[&](size_t x,size_t y,size_t n) {
					stagingUsed=(stagingUsed+3)&~size_t(3);const size_t offset=stagingUsed;stagingUsed+=n*pixel;
					memcpy((uint8_t*)resources->shiftStaging.contents+offset,(const uint8_t*)mesh->data()+y*stride+x*pixel,n*pixel);
					if(trace)trace->uploadBytes+=n*pixel;
					[shiftBlit copyFromBuffer:resources->shiftStaging sourceOffset:offset toBuffer:next destinationOffset:y*stride+x*pixel size:n*pixel];});
				resources->meshSpare=resources->mesh;resources->mesh=next;[shiftBlit endEncoding];
			} else if(gpuDx || gpuDy) {
				const size_t stride=width*sizeof(RemasterSurfaceMesh::Cell),bytes=stride*height;
				auto &previous=resources->fieldUploads[7];const auto *data=reinterpret_cast<const uint8_t*>(mesh->data());
				if(previous.previous.size()!=bytes || memcmp(previous.previous.data(),data,bytes)) {
					memcpy(resources->mesh.contents,data,bytes);previous.previous.assign(data,data+bytes);previous.rowBytes=stride;
					visibilityDirty=true;if(trace)trace->uploadBytes+=bytes;
				}
			} else visibilityDirty |= resources->fieldUploads[7].update(mesh->data(), width*sizeof(RemasterSurfaceMesh::Cell), height,
				[&](size_t y, size_t rows) { const size_t stride = width*sizeof(RemasterSurfaceMesh::Cell);
					if(trace)trace->uploadBytes+=rows*stride;
					memcpy(static_cast<uint8_t *>(resources->mesh.contents)+y*stride,
						reinterpret_cast<const uint8_t *>(mesh->data())+y*stride, rows*stride); });
			if (!visibilityBlocksTexture || !resources->sourcePower)
				return false;
			if (visibilityDirty)
			{
			id<MTLComputeCommandEncoder> visibilityBlocksEncoder = stageCounters.encoder(commandBuffer, "visibility_blocks");
			if (!visibilityBlocksEncoder)
				return false;
			[visibilityBlocksEncoder setComputePipelineState:remasterVisibilityBlocksPipelineState];
			[visibilityBlocksEncoder setTexture:occlusionTexture atIndex:0];
			[visibilityBlocksEncoder setTexture:heightTexture atIndex:1];
			[visibilityBlocksEncoder setTexture:surfaceTexture atIndex:2];
			[visibilityBlocksEncoder setTexture:visibilityBlocksTexture atIndex:3];
			[visibilityBlocksEncoder setBuffer:resources->mesh offset:0 atIndex:0];
			[visibilityBlocksEncoder dispatchThreadgroups:MTLSizeMake(((width + 3) / 4 + 7) / 8,
				((height + 3) / 4 + 7) / 8, 1)
				threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
			[visibilityBlocksEncoder endEncoding];
			}
			presentationTexture = resources->output;
			MTLTextureDescriptor *radianceDescriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float
				width:width height:height mipmapped:NO];
			radianceDescriptor.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
			if (measureGi)
				radianceDescriptor.storageMode = MTLStorageModeShared;
			id<MTLTexture> directTexture = measureGi ? [metalDevice newTextureWithDescriptor:radianceDescriptor] : resources->direct;
			const auto sourceBuildStarted = std::chrono::steady_clock::now();
			RemasterLightingTrace::Scope scanTimer(trace,RemasterLightingTrace::Scan);
			// Retain all authored emitting pixels before optional patch aggregation.
			std::vector<uint32_t> emitterPixels;
			for (uint32_t pixel = 0; pixel < static_cast<uint32_t>(width * height); pixel++)
				if (participation[pixel * 2] > 127 && emission[pixel * 4 + 3] &&
					(emission[pixel * 4] || emission[pixel * 4 + 1] || emission[pixel * 4 + 2]))
				{
					emitterPixels.push_back(pixel);
					if ((*mesh)[pixel].emissionDepth > 0) frameDepthEmitterCount++;
					if (panelMetrics) {
						// Effective source signature ignores transient instance IDs, but includes
						// location, emission, shading geometry and visibility endpoint geometry.
						auto hash = [&](const void *data, size_t bytes) {
							const auto *p = static_cast<const uint8_t *>(data);
							for (size_t j = 0; j < bytes; j++) frameEmitterSignature = (frameEmitterSignature ^ p[j]) * 1099511628211ull;
						};
						hash(&pixel, sizeof(pixel)); hash(emission + pixel*4, 4);
						hash(surfaceField + pixel*4, sizeof(float)*4);
						hash(&(*mesh)[pixel], sizeof(RemasterSurfaceMesh::Cell));
					}
				}
			const uint32_t emitterCount = static_cast<uint32_t>(emitterPixels.size());
			scanTimer.stop();
			RemasterLightingTrace::Scope sphereTimer(trace,RemasterLightingTrace::Spheres);
			const RemasterDebugLight light = GetRemasterDebugLight();
			// Immutable authored/adapter lights use the same physical sphere transport
			// as the session light, independently of whether that light is enabled.
			std::vector<RemasterGpuLight> sceneLights;
			if (frame) for (const auto &source : frame->lights)
				if (source.radius > 0 && source.intensity > 0)
				{
					RemasterGpuLight sphere = {};
					sphere.position = {source.x, source.y, source.z};
					sphere.radius = source.radius;
					sphere.intensity = source.intensity / 25.0f;
					sphere.color = {std::pow(source.red, 2.2f), std::pow(source.green, 2.2f), std::pow(source.blue, 2.2f)};
					sphere.sampleCount = lightingView == RemasterLightingView::Visibility || measureGi ||
						std::getenv("S9X_REMASTER_FULL_SPHERE_SAMPLES") ? 128 :
						S9xRemasterSphereSamples(source.x, source.y, source.radius, width, height);
					sphere.firstSample = frameSphereSampleCount;
					sphere.hideSource = source.hideSource;
					frameSphereSampleCount += sphere.sampleCount;
					sceneLights.push_back(sphere);
					if (panelMetrics)
					{
						// Hash fields explicitly, excluding SIMD padding.
						const float values[] = {source.x, source.y, source.z, source.radius,
							source.intensity, source.red, source.green, source.blue};
						const auto *bytes = reinterpret_cast<const uint8_t *>(values);
						for (size_t j = 0; j < sizeof(values); j++)
							frameEmitterSignature = (frameEmitterSignature ^ bytes[j]) * 1099511628211ull;
					}
				}
			id<MTLBuffer> sceneLightBuffer=UploadRemasterSceneLights(*resources,sceneLights,trace);
			if (!sceneLightBuffer) return false;
			// Connections per receiver controls indirect transport. Stochastic Direct
			// remains an explicit experiment, never the default live shadow path.
			uint32_t sampledDirectConnections = 0;
			if (const char *value = std::getenv("S9X_REMASTER_DIRECT_SAMPLES")) {
				char *end = nullptr;
				long parsed = std::strtol(value, &end, 10);
				if (end != value && *end == '\0' && parsed >= 1 && parsed <= 4096)
					sampledDirectConnections = static_cast<uint32_t>(parsed);
			}
			const bool sampledDirect = sampledDirectConnections && remasterSampledDirectPipelineState &&
				lightingView != RemasterLightingView::Visibility && !measureGi && !light.enabled &&
				!std::getenv("S9X_REMASTER_EXHAUSTIVE_DIRECT");
			bool hybridEnabled = false;
			auto hybridConfig = RemasterEffectiveHybridSettings(frame,hybridEnabled);
			const bool hybridDirect = hybridEnabled && remasterHybridDirectPipelineState && !sampledDirect &&
				lightingView != RemasterLightingView::Visibility && !measureGi && !light.enabled &&
				!std::getenv("S9X_REMASTER_EXHAUSTIVE_DIRECT");
			const bool hybridAnimatedSeed = std::getenv("S9X_REMASTER_HYBRID_FRAME_SEED") != nullptr;
			if (trace) {
				trace->hybridEnabled = hybridDirect;
				trace->hybridCutoff = hybridConfig.tau;
				trace->hybridTailSamples = hybridConfig.tailSamples;
				trace->hybridEnvOverrides = std::getenv("S9X_REMASTER_HYBRID_DIRECT") ||
					std::getenv("S9X_REMASTER_HYBRID_TAU") || std::getenv("S9X_REMASTER_HYBRID_TAIL_SAMPLES") ||
					std::getenv("S9X_REMASTER_HYBRID_EXACT_RADIUS") ||
					std::getenv("S9X_REMASTER_HYBRID_SEED") || hybridAnimatedSeed || std::getenv("S9X_REMASTER_HYBRID_COUNTS");
			}
			// Comparison override retains the expanded sampled representation.
			const bool collapsedDepth = sampledDirect && !std::getenv("S9X_REMASTER_EXPANDED_SAMPLED_DEPTH");
			const uint32_t sourceFlag = collapsedDepth ? 0x80000000u : 0u;
			const bool clusteringAvailable = frame &&
				lightingView != RemasterLightingView::Visibility && !measureGi &&
				remasterPreparePatchesPipelineState && remasterClusteredDirectPipelineState && remasterClusteredBatchedPipelineState;
			const bool clustered = clusteringAvailable && frame->representativeEmitters > 0;
			hybridConfig.clustered = clustered;
			sphereTimer.stop();
			RemasterLightingTrace::Scope hiddenTimer(trace,RemasterLightingTrace::Hidden);
			const auto hiddenSamples = frame ? S9xRemasterHiddenDirectSamples(*frame, collapsedDepth, clusteringAvailable) : std::vector<RemasterHiddenDirectSample>{};
			RemasterLightingTrace::traffic(RemasterLightingTrace::Hidden,frame?frame->hiddenEmitters.size()*sizeof(RemasterFrameHiddenEmitter):0,hiddenSamples.size()*sizeof(RemasterHiddenDirectSample));
            hiddenTimer.stop();
			if (panelMetrics) for (const auto &s:hiddenSamples) {
				const auto *bytes=reinterpret_cast<const uint8_t *>(&s);
				for(size_t j=0;j<sizeof(s);j++)frameEmitterSignature=(frameEmitterSignature^bytes[j])*1099511628211ull;
			}
			std::vector<RemasterEmitterPatch> patches;
			RemasterLightingTrace::Scope clusterTimer(trace,RemasterLightingTrace::Cluster);
			if (clustered) patches = S9xRemasterEmitterPatches(*frame, emission, participation, *mesh, selectedChannels);
			RemasterLightingTrace::traffic(RemasterLightingTrace::Cluster,size_t(width)*height*(sizeof(RemasterSurfaceMesh::Cell)+6),patches.size()*sizeof(RemasterEmitterPatch));
            clusterTimer.stop(); framePatchCount=static_cast<uint32_t>(patches.size());
			RemasterLightingTrace::Scope sourcesTimer(trace,RemasterLightingTrace::Sources);
			std::vector<vector_uint2> directSources;
			if (clustered) {
				for (uint32_t p = 0; p < patches.size(); p++) {
					uint32_t pixel = patches[p].members[0];
					bool depthLayout = (patches[p].mode & 1u) ? (patches[p].mode & 2u) : (*mesh)[pixel].emissionDepth > 0;
					for (uint32_t sample = 0, count = !collapsedDepth && depthLayout ? 4 : 1; sample < count; sample++)
						directSources.push_back(vector_uint2{pixel, (p*4+sample) | sourceFlag});
				}
			} else for (uint32_t pixel : emitterPixels)
				for (uint32_t sample = 0, count = !collapsedDepth && (*mesh)[pixel].emissionDepth > 0.0f ? 4 : 1; sample < count; sample++)
					directSources.push_back(vector_uint2{pixel, sample | sourceFlag});
			const uint32_t visibleSampleCount = static_cast<uint32_t>(directSources.size());
			uint32_t hiddenStratum = 0;
			for (const auto &s : hiddenSamples)
				directSources.push_back(vector_uint2{UINT32_MAX,s.normal[3] < 0 ? hiddenStratum++%4 : 0});
			const uint32_t directSampleCount = static_cast<uint32_t>(directSources.size());
			frameSphereCount = static_cast<uint32_t>(sceneLights.size()) + uint32_t(light.enabled);
			if (light.enabled) frameSphereSampleCount += 128;
			sourceBuildMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - sourceBuildStarted).count();
			frameEmitterCount = emitterCount;
			frameDirectSampleCount = directSampleCount;
			TraceRemasterStairPresentation("transport", width, height, resourceSlot,
				sceneLights.size(), emitterCount, directSampleCount + frameSphereSampleCount);
			const size_t sourceBytes = std::max<size_t>(1, directSampleCount) * sizeof(vector_uint2);
			const size_t sampleBytes = std::max<size_t>(1, directSampleCount) * sizeof(vector_float4) * 4;
			if (!resources->directSources || resources->directSources.length < sourceBytes)
			{
				if(trace)trace->allocations++;
				resources->directSources = [metalDevice newBufferWithLength:sourceBytes options:MTLResourceStorageModeShared];
			}
			if (!resources->directSamples || resources->directSamples.length < sampleBytes)
			{
				if(trace)trace->allocations++;
				resources->directSamples = [metalDevice newBufferWithLength:sampleBytes options:MTLResourceStorageModePrivate];
			}
			if (!resources->directSources || !resources->directSamples) return false;
			if (directSampleCount) {memcpy(resources->directSources.contents, directSources.data(), sourceBytes);if(trace)trace->uploadBytes+=sourceBytes;}
			if (clustered) {
				size_t bytes = std::max<size_t>(1, patches.size())*sizeof(RemasterEmitterPatch);
				if (!resources->emitterPatches || resources->emitterPatches.length < bytes)
				{
					if(trace)trace->allocations++;
					resources->emitterPatches = [metalDevice newBufferWithLength:bytes options:MTLResourceStorageModeShared];
				}
				if (!resources->emitterPatches) return false;
				if (!patches.empty()) {memcpy(resources->emitterPatches.contents, patches.data(), bytes);if(trace)trace->uploadBytes+=bytes;}
			}
			sourcesTimer.stop();
			RemasterLightingTrace::Scope encodeTimer(trace,RemasterLightingTrace::Encode);
            RemasterLightingTrace::traffic(RemasterLightingTrace::Encode,directSources.size()*sizeof(vector_uint2)+patches.size()*sizeof(RemasterEmitterPatch));
			RemasterLightingUniforms uniforms = { static_cast<uint32_t>(width), static_cast<uint32_t>(height),
				static_cast<uint32_t>(lightingView), 0, 0, 0, indirectRoughness, originalSceneContribution,
				heightPreviewMultiplier, 0.0f, 0,
					std::max<uint32_t>(1, samplesPerFrame), ++remasterRandomSeed, reflectanceBoost, { normalizedCameraDirection.x,
					normalizedCameraDirection.y, normalizedCameraDirection.z, 0.0f }, {}, {} };
			const uint64_t previewRange = remasterHeightPreviewRange.load(std::memory_order_relaxed);
			if (frame && frame->directionalLight.enabled && S9xRemasterValidDirectionalLight(frame->directionalLight) &&
				!(RemasterBenchmarkActive() && std::getenv("S9X_REMASTER_BENCHMARK_DIRECTIONAL_OFF")))
			{
				const auto &d = frame->directionalLight.direction;
				const auto &c = frame->directionalLight.color;
				const float length = std::sqrt(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]);
				uniforms.directionalDirection = {d[0]/length, d[1]/length, d[2]/length, 0};
				uniforms.directionalColorBrightness = {c[0], c[1], c[2], frame->directionalLight.brightness};
			}
			uniforms.lightCount = static_cast<uint32_t>(sceneLights.size());
			uniforms.heightPreviewRange = { static_cast<float>(int32_t(uint32_t(previewRange))),
				static_cast<float>(int32_t(uint32_t(previewRange >> 32))), float(frameSphereSampleCount),
				std::getenv("S9X_REMASTER_FULL_SPHERE_SAMPLES") ? 1.0f : 0.0f };
			if (light.enabled)
			{
				uniforms.debugPositionRadius = { light.x * width, light.y * height, light.height, light.radius };
				uniforms.debugColorIntensity = { std::pow(light.red, 2.2f), std::pow(light.green, 2.2f),
					std::pow(light.blue, 2.2f), light.intensity / 25.0f };
			}
			// Hashes (including the metrics-only emitter signature) are not exact
			// identities. Snapshot the ordered effective inputs, including layout.
			const bool cacheableDirect = !measureGi && !sampledDirect &&
				!(hybridDirect && (hybridAnimatedSeed || hybridConfig.counts)) &&
				debugMode == RemasterDebugMode::Original &&
				(lightingView == RemasterLightingView::Composite ||
				 lightingView == RemasterLightingView::DirectContribution ||
				 lightingView == RemasterLightingView::IndirectContribution ||
				 lightingView == RemasterLightingView::DirectAndIndirectContribution) &&
				!std::getenv("S9X_REMASTER_DISABLE_DIRECT_REUSE");
			std::vector<uint8_t> directKey;
			if (cacheableDirect)
			{
				auto append = [&](const void *data, size_t size) {
					const auto *length = reinterpret_cast<const uint8_t *>(&size);
					directKey.insert(directKey.end(), length, length + sizeof(size));
					if (size) { const auto *bytes = static_cast<const uint8_t *>(data);
						directKey.insert(directKey.end(), bytes, bytes + size); }
				};
				auto directUniforms = uniforms;
				// Exhaustive prepared Direct/directional transport never reads RNG.
				directUniforms.randomSeed = 0;
				append(&directUniforms, sizeof(directUniforms));
				// Preserve the exact off-state key bytes; enabled settings are part
				// of the completion-gated identity, including the stable seed.
				if (hybridDirect) { append(&hybridDirect,sizeof(hybridDirect)); append(&hybridConfig,sizeof(hybridConfig)); }
				append(buffer, size_t(width) * height * 4); // receiver albedo
				append(directSources.data(), directSources.size() * sizeof(vector_uint2));
				append(patches.data(), patches.size() * sizeof(RemasterEmitterPatch));
				append(hiddenSamples.data(), hiddenSamples.size() * sizeof(RemasterHiddenDirectSample));
				append(sceneLights.data(), sceneLights.size() * sizeof(RemasterGpuLight));
				append(&clustered, sizeof(clustered));
				const bool serial = std::getenv("S9X_REMASTER_SERIAL_DIRECT") != nullptr;
				append(&serial, sizeof(serial));
			}
			const bool localDirectHit = cacheableDirect && hadDirectResult && !rebuildTextures &&
				!visibilityDirty && !directFieldsDirty && directKey == resources->directResultKey;
			const bool sharingEnabled = cacheableDirect && !rebuildTextures &&
				!std::getenv("S9X_REMASTER_DISABLE_DIRECT_SHARING");
			std::shared_ptr<RemasterSharedDirectResult> sharedSource;
			if (sharingEnabled && !localDirectHit) {
				std::lock_guard<std::mutex> sharedLock(sharedDirectMutex);
				auto source = sharedDirectResult;
				if (source && source->device == metalDevice && source->queue == metalCommandQueue &&
					source->texture.width == NSUInteger(width) && source->texture.height == NSUInteger(height) &&
					source->producer.status >= MTLCommandBufferStatusCommitted &&
					source->producer.status != MTLCommandBufferStatusError && source->key == directKey) {
					bool identical = true;
					for (size_t i = 0; i < source->fields.size(); ++i)
						identical &= source->fields[i] == resources->fieldUploads[i].previous;
					if (identical) sharedSource = source;
				}
			}
			const bool reuseDirect = localDirectHit || bool(sharedSource);
			if (trace) {
				trace->directReuse = sharedSource ? "shared-copy" : localDirectHit ? "hit" : "miss";
				trace->directReuseReason = reuseDirect ? "" : !cacheableDirect ? "bypass" :
					rebuildTextures ? "allocation" : "inputs-or-unavailable";
			}
			if (sharedSource) {
				id<MTLBlitCommandEncoder> copy = [commandBuffer blitCommandEncoder];
				if (!copy) return false;
				[copy copyFromTexture:sharedSource->texture sourceSlice:0 sourceLevel:0
					sourceOrigin:MTLOriginMake(0,0,0) sourceSize:MTLSizeMake(width,height,1)
					toTexture:resources->directResult destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0,0,0)];
				[copy endEncoding];
			}
			id<MTLComputeCommandEncoder> computeEncoder = stageCounters.encoder(commandBuffer, "emission_seed");
			const auto directEncodeStarted = std::chrono::steady_clock::now();
			[computeEncoder setComputePipelineState:remasterLightingPipelineState];
			[computeEncoder setTexture:sourceTexture atIndex:0];
			[computeEncoder setTexture:occlusionTexture atIndex:1];
			[computeEncoder setTexture:presentationTexture atIndex:2];
			[computeEncoder setTexture:emissionTexture atIndex:3];
			[computeEncoder setTexture:heightTexture atIndex:4];
			[computeEncoder setTexture:surfaceTexture atIndex:5];
			[computeEncoder setTexture:directTexture atIndex:6];
			[computeEncoder setTexture:participationTexture atIndex:7];
			[computeEncoder setTexture:oppositeFacingTexture atIndex:8];
			[computeEncoder setBytes:&uniforms length:sizeof(uniforms) atIndex:0];
			[computeEncoder setBuffer:sceneLightBuffer offset:0 atIndex:1];
			[computeEncoder dispatchThreads:MTLSizeMake(width, height, 1)
				threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
			[computeEncoder endEncoding];
			directEncodeMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - directEncodeStarted).count();
			if (visibleSampleCount)
			{
				id<MTLComputeCommandEncoder> prepare = stageCounters.encoder(commandBuffer, "prepare_direct");
				if (!prepare) return false;
				prepare.label = @"Prepare direct emitter samples";
				[prepare setComputePipelineState:clustered ? remasterPreparePatchesPipelineState : remasterPrepareDirectPipelineState];
				[prepare setTexture:occlusionTexture atIndex:0];
				[prepare setTexture:heightTexture atIndex:1];
				[prepare setTexture:surfaceTexture atIndex:2];
				[prepare setTexture:directTexture atIndex:3];
				[prepare setBuffer:resources->directSources offset:0 atIndex:0];
				[prepare setBuffer:resources->directSamples offset:0 atIndex:1];
				if (clustered) [prepare setBuffer:resources->emitterPatches offset:0 atIndex:4];
				[prepare setBuffer:resources->mesh offset:0 atIndex:2];
				[prepare setBytes:&visibleSampleCount length:sizeof(visibleSampleCount) atIndex:3];
				[prepare dispatchThreadgroups:MTLSizeMake((visibleSampleCount + 63) / 64, 1, 1)
					threadsPerThreadgroup:MTLSizeMake(64, 1, 1)];
				[prepare endEncoding];
			}
			if (!hiddenSamples.empty()) {
				id<MTLBuffer> hiddenBuffer=[metalDevice newBufferWithBytes:hiddenSamples.data()
					length:hiddenSamples.size()*sizeof(RemasterHiddenDirectSample) options:MTLResourceStorageModeShared];
				if (!hiddenBuffer) return false;
				id<MTLBlitCommandEncoder> copy=[commandBuffer blitCommandEncoder];
				[copy copyFromBuffer:hiddenBuffer sourceOffset:0 toBuffer:resources->directSamples
					destinationOffset:visibleSampleCount*sizeof(RemasterHiddenDirectSample)
					size:hiddenSamples.size()*sizeof(RemasterHiddenDirectSample)];
				[copy endEncoding];
			}
            perRayDispatch = PrepareRemasterPerRayCache(commandBuffer,stageCounters,*resources,
                frame,directSources,patches,hiddenSamples,visibleSampleCount,clustered,
                !measureGi && !sampledDirect && lightingView != RemasterLightingView::Visibility,
                reuseDirect,!RemasterPerRayTimingOnly() &&
                (panelMetrics || (trace && trace->id) || std::getenv("S9X_REMASTER_PER_RAY_COUNTS")));
            if (trace) { trace->perRayOutcome=perRayDispatch.outcome; trace->perRayBytes=perRayDispatch.bytes;
                trace->roomRayChunkHits=perRayDispatch.chunkHits;trace->roomRayChunksRetained=perRayDispatch.chunkRetained;
                trace->roomRayChunksReturning=perRayDispatch.chunkReturning;trace->roomRayAllocatedBytes=perRayDispatch.allocatedBytes; }
			if (measureGi)
			{
				id<MTLTexture> discardedPreviousIndirect = [metalDevice newTextureWithDescriptor:radianceDescriptor];
				id<MTLTexture> discardedNextIndirect = [metalDevice newTextureWithDescriptor:radianceDescriptor];
				for (uint32_t stage = 1; stage <= 3; stage++)
				{
					diagnosticStageTextures[stage - 1] = [metalDevice newTextureWithDescriptor:radianceDescriptor];
					uniforms.passIndex = 0;
					uniforms.diagnosticStage = stage;
					uniforms.padding = 2.0f;
					id<MTLComputeCommandEncoder> diagnosticEncoder = [commandBuffer computeCommandEncoder];
					RemasterPerRayDispatch{}.bind(diagnosticEncoder,resources->directSamples);
					[diagnosticEncoder setComputePipelineState:remasterIndirectPipelineState];
					[diagnosticEncoder setTexture:sourceTexture atIndex:0];
					[diagnosticEncoder setTexture:occlusionTexture atIndex:1];
					[diagnosticEncoder setTexture:surfaceTexture atIndex:2];
					[diagnosticEncoder setTexture:heightTexture atIndex:3];
					[diagnosticEncoder setTexture:participationTexture atIndex:4];
					[diagnosticEncoder setTexture:directTexture atIndex:5];
					[diagnosticEncoder setTexture:discardedPreviousIndirect atIndex:6];
					[diagnosticEncoder setTexture:diagnosticStageTextures[stage - 1] atIndex:7];
					[diagnosticEncoder setTexture:discardedNextIndirect atIndex:8];
					[diagnosticEncoder setTexture:oppositeFacingTexture atIndex:9];
					[diagnosticEncoder setTexture:visibilityBlocksTexture atIndex:10];
					[diagnosticEncoder setTexture:reflectanceTexture atIndex:11];
					[diagnosticEncoder setBuffer:resources->mesh offset:0 atIndex:3];
					[diagnosticEncoder setBuffer:resources->directSamples offset:0 atIndex:4];
					[diagnosticEncoder setBuffer:sceneLightBuffer offset:0 atIndex:8];
					[diagnosticEncoder setBytes:&uniforms length:sizeof(uniforms) atIndex:0];
					[diagnosticEncoder setBuffer:resources->directSources offset:0 atIndex:1];
					[diagnosticEncoder setBytes:&directSampleCount length:sizeof(directSampleCount) atIndex:2];
					[diagnosticEncoder dispatchThreads:MTLSizeMake(width, height, 1)
						threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
					[diagnosticEncoder endEncoding];
				}
				uniforms.diagnosticStage = 0;
			}
			{
				id<MTLTexture> bounceTextures[2] = { resources->bounce[0], resources->bounce[1] };
				id<MTLTexture> indirectTextures[2] = { resources->indirect[0], resources->indirect[1] };
				id<MTLTexture> finalIndirect = nil;
				id<MTLTexture> finalDirect = nil;
				const bool visibilityView = lightingView == RemasterLightingView::Visibility;
				const bool directOnly = lightingView == RemasterLightingView::DirectContribution && !measureGi;
				const uint32_t transportBounceCount = visibilityView || directOnly ? 0 : indirectBounceCount;
				// One transport pass per frame; the profile count means connections
				// per receiver, not repeated full-frame samples or temporal averaging.
				const uint32_t connectionCount = uniforms.sampleCount;
				{
						uniforms.sampleIndex = 0;
						uniforms.passIndex = 0;
						uniforms.diagnosticStage = visibilityView ? 4 : 0;
						uniforms.sampleCount = 1;
						uniforms.padding = 2.0f; // Prepared, camera-independent Lambertian Direct.
					{
						finalDirect = measureGi ? [metalDevice newTextureWithDescriptor:radianceDescriptor] : resources->directResult;
						diagnosticDirectTexture = measureGi ? finalDirect : nil;
						if (sampledDirect) uniforms.sampleCount = sampledDirectConnections;
						const auto batches = S9xRemasterDirectBatches(size_t(width) * height,
							directSampleCount + frameSphereSampleCount);
						const uint32_t batchCount = batches.count;
						const size_t partialBytes = batches.bytes;
						const bool batchedDirect = !sampledDirect && !visibilityView && !measureGi && batchCount > 1 &&
							!hybridDirect &&
							partialBytes <= 64 * 1024 * 1024 && !std::getenv("S9X_REMASTER_SERIAL_DIRECT");
						if (batchedDirect)
						{
							uniforms.sampleCount = batches.samples;
							frameDirectBatchSize = batches.samples;
							if (!resources->directPartials || resources->directPartials.length < partialBytes)
								resources->directPartials = [metalDevice newBufferWithLength:partialBytes options:MTLResourceStorageModePrivate];
							if (!resources->directPartials) return false;
						}
						if (!reuseDirect)
						{
						id<MTLComputeCommandEncoder> directEncoder = stageCounters.encoder(commandBuffer, "direct_transport");
						directEncoder.label = @"Direct light transport";
						const auto directEncodeStarted = std::chrono::steady_clock::now();
						if (hybridDirect) {
							if (hybridAnimatedSeed) hybridConfig.seed ^= uniforms.randomSeed;
							id<MTLBuffer> statistics = [metalDevice newBufferWithLength:hybridConfig.counts ? size_t(width)*height*16 : 16 options:MTLResourceStorageModeShared];
							[directEncoder setBytes:&hybridConfig length:sizeof(hybridConfig) atIndex:9];
							[directEncoder setBuffer:statistics offset:0 atIndex:10];
							if (hybridConfig.counts) {
								NSString *prefix = [NSString stringWithUTF8String:std::getenv("S9X_REMASTER_HYBRID_COUNTS")];
								[commandBuffer addCompletedHandler:^(id<MTLCommandBuffer> cb) {
									if (cb.status == MTLCommandBufferStatusCompleted) {
										NSString *path = [prefix stringByAppendingFormat:@"-%u.bin",uniforms.randomSeed];
										[[NSData dataWithBytes:statistics.contents length:size_t(width)*height*16] writeToFile:path atomically:YES];
									}
								}];
							}
						}
						[directEncoder setComputePipelineState:hybridDirect ? remasterHybridDirectPipelineState : sampledDirect ? remasterSampledDirectPipelineState : visibilityView ? remasterIndirectPipelineState : clustered ? (batchedDirect ? remasterClusteredBatchedPipelineState : remasterClusteredDirectPipelineState) : batchedDirect ? remasterBatchedDirectPipelineState : remasterDirectTransportPipelineState];
						[directEncoder setBuffer:clustered ? resources->emitterPatches : resources->directSources offset:0 atIndex:6];
						[directEncoder setBuffer:clustered ? resources->emitterPatches : resources->directSources offset:0 atIndex:7];
						[directEncoder setTexture:sourceTexture atIndex:0];
						[directEncoder setTexture:occlusionTexture atIndex:1];
						[directEncoder setTexture:surfaceTexture atIndex:2];
						[directEncoder setTexture:heightTexture atIndex:3];
						[directEncoder setTexture:participationTexture atIndex:4];
						[directEncoder setTexture:directTexture atIndex:5];
						[directEncoder setTexture:indirectTextures[1] atIndex:6];
						[directEncoder setTexture:finalDirect atIndex:7];
						[directEncoder setTexture:indirectTextures[0] atIndex:8];
						[directEncoder setTexture:oppositeFacingTexture atIndex:9];
						[directEncoder setTexture:visibilityBlocksTexture atIndex:10];
						[directEncoder setTexture:reflectanceTexture atIndex:11];
						perRayDispatch.bind(directEncoder,resources->directSamples);
						[directEncoder setBuffer:resources->mesh offset:0 atIndex:3];
						[directEncoder setBuffer:sceneLightBuffer offset:0 atIndex:8];
						[directEncoder setBuffer:resources->directSamples offset:0 atIndex:4];
						[directEncoder setBuffer:batchedDirect ? resources->directPartials : resources->directSamples offset:0 atIndex:5];
						[directEncoder setBytes:&uniforms length:sizeof(uniforms) atIndex:0];
						[directEncoder setBuffer:resources->directSources offset:0 atIndex:1];
						[directEncoder setBytes:&directSampleCount length:sizeof(directSampleCount) atIndex:2];
						// Optional immutable input packet for offline Direct cost attribution.
						static bool snapshotWritten = false;
						const auto snapshotTag = GetRemasterBenchmarkTag();
						if (const char *path = std::getenv("S9X_REMASTER_DIRECT_SNAPSHOT"))
							if (!snapshotWritten && RemasterBenchmarkActive() &&
								RemasterBenchmarkDeterministicPresentation() && snapshotTag.measured &&
								snapshotTag.caseIndex == 0 && batchedDirect && !clustered)
							{
								snapshotWritten = true;
								NSString *directory = [NSString stringWithUTF8String:path];
								NSError *error = nil;
								bool ok = ![[NSFileManager defaultManager] fileExistsAtPath:directory] &&
									[[NSFileManager defaultManager] createDirectoryAtPath:directory
									withIntermediateDirectories:NO attributes:nil error:&error];
								auto save = [&](NSString *name, const void *bytes, size_t length) {
									if (!ok) return;
									ok = [[NSData dataWithBytes:bytes length:length] writeToFile:
										[directory stringByAppendingPathComponent:name] options:NSDataWritingAtomic error:&error];
								};
								const size_t pixels = size_t(width) * height;
								save(@"uniforms.bin", &uniforms, sizeof(uniforms));
								save(@"source.bin", buffer, pixels * 4);
								save(@"occlusion.bin", occlusion, pixels * 2);
								save(@"emission.bin", emission, pixels * 4);
								save(@"height-rg32float-v2.bin", heightField, pixels * 2 * sizeof(float));
								save(@"surface.bin", surfaceField, pixels * 16);
								save(@"participation.bin", participation, pixels * 2);
								save(@"opposite.bin", oppositeFacing, pixels);
								save(@"reflectance.bin", reflectance, pixels * 16);
								save(@"mesh.bin", mesh->data(), pixels * sizeof(RemasterSurfaceMesh::Cell));
								save(@"sources.bin", directSources.data(), directSampleCount * sizeof(vector_uint2));
								NSLog(@"Remaster Direct snapshot frame=%u: %@", snapshotTag.frame,
									ok ? directory : error ? error.localizedDescription : @"Output directory already exists");
								wroteDirectSnapshot = ok;
								}
						[directEncoder dispatchThreads:MTLSizeMake(width, height, batchedDirect ? batchCount : 1)
							threadsPerThreadgroup:transportThreads];
						[directEncoder endEncoding];
						if (batchedDirect)
						{
							id<MTLComputeCommandEncoder> reduce = stageCounters.encoder(commandBuffer, "direct_reduce");
							[reduce setComputePipelineState:remasterReduceDirectPipelineState];
							[reduce setBuffer:resources->directPartials offset:0 atIndex:0];
							[reduce setBytes:&batchCount length:sizeof(batchCount) atIndex:1];
							[reduce setBytes:&uniforms length:sizeof(uniforms) atIndex:2];
							[reduce setTexture:finalDirect atIndex:0];
							[reduce setTexture:indirectTextures[0] atIndex:1];
							[reduce setTexture:sourceTexture atIndex:2];
							[reduce setTexture:reflectanceTexture atIndex:3];
							[reduce setTexture:indirectTextures[1] atIndex:4];
							[reduce dispatchThreads:MTLSizeMake(width, height, 1) threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
							[reduce endEncoding];
						}
						directEncodeMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - directEncodeStarted).count();
						}
						else
						{
							// Direct normally resets the indirect accumulator. A previous
							// even bounce may have overwritten it; never reuse that seed.
							if (!remasterClearIndirectSeedPipelineState) return false;
							id<MTLComputeCommandEncoder> clear = stageCounters.encoder(commandBuffer, "indirect_seed");
							[clear setComputePipelineState:remasterClearIndirectSeedPipelineState];
							[clear setTexture:indirectTextures[0] atIndex:0];
							[clear dispatchThreads:MTLSizeMake(width, height, 1) threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
							[clear endEncoding];
						}
					}

					if (!reuseDirect && !visibilityView && uniforms.directionalColorBrightness.w > 0)
					{
						if (!remasterDirectionalPipelineState) return false;
						id<MTLComputeCommandEncoder> directional = stageCounters.encoder(commandBuffer, "direct_directional");
						[directional setComputePipelineState:remasterDirectionalPipelineState];
						[directional setTexture:sourceTexture atIndex:0];
						[directional setTexture:occlusionTexture atIndex:1];
						[directional setTexture:surfaceTexture atIndex:2];
						[directional setTexture:heightTexture atIndex:3];
						[directional setTexture:participationTexture atIndex:4];
						[directional setTexture:finalDirect atIndex:7];
						[directional setTexture:oppositeFacingTexture atIndex:9];
						[directional setTexture:visibilityBlocksTexture atIndex:10];
						[directional setTexture:reflectanceTexture atIndex:11];
						[directional setBytes:&uniforms length:sizeof(uniforms) atIndex:0];
						[directional setBuffer:resources->mesh offset:0 atIndex:3];
						[directional dispatchThreads:MTLSizeMake(width, height, 1) threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
						[directional endEncoding];
					}
					if (cacheableDirect) {
						if (!reuseDirect && sharingEnabled) {
							auto snapshot = std::make_shared<RemasterSharedDirectResult>();
							snapshot->texture = [metalDevice newTextureWithDescriptor:radianceDescriptor];
							if (snapshot->texture) {
								snapshot->device = metalDevice; snapshot->queue = metalCommandQueue;
								snapshot->producer = commandBuffer; snapshot->key = directKey;
								for (size_t i=0; i<snapshot->fields.size(); ++i)
									snapshot->fields[i] = resources->fieldUploads[i].previous;
								{ std::lock_guard<std::mutex> sharedLock(sharedDirectMutex);
									snapshot->generation = sharedDirectGeneration; }
								id<MTLBlitCommandEncoder> copy = [commandBuffer blitCommandEncoder];
								if (!copy) return false;
								[copy copyFromTexture:finalDirect sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0)
									sourceSize:MTLSizeMake(width,height,1) toTexture:snapshot->texture destinationSlice:0
									destinationLevel:0 destinationOrigin:MTLOriginMake(0,0,0)];
								[copy endEncoding]; pendingSharedDirect = snapshot;
							}
						}
						resources->directResultKey = std::move(directKey);
						publishDirectResult = true;
					}
					// Direct is deterministic and need not be recomputed for each indirect sample.
					uniforms.diagnosticStage = 0;
					uniforms.sampleCount = connectionCount;
					id<MTLTexture> previousBounce = finalDirect;
					for (uint32_t bounce = 0; bounce < transportBounceCount; bounce++)
					{
						const uint32_t current = (bounce + 1) & 1;
						const uint32_t previous = current ^ 1;
						uniforms.passIndex = bounce + 1;
						id<MTLComputeCommandEncoder> leavesEncoder = stageCounters.encoder(commandBuffer, "source_power");
						[leavesEncoder setComputePipelineState:remasterSourcePowerLeavesPipelineState];
						[leavesEncoder setTexture:previousBounce atIndex:0];
						[leavesEncoder setTexture:participationTexture atIndex:1];
						[leavesEncoder setBuffer:resources->sourcePower offset:0 atIndex:0];
						[leavesEncoder setBytes:&resources->sourceLeafCount length:sizeof(uint32_t) atIndex:1];
						[leavesEncoder dispatchThreads:MTLSizeMake(resources->sourceLeafCount, 1, 1)
							threadsPerThreadgroup:MTLSizeMake(256, 1, 1)];
						[leavesEncoder endEncoding];
						for (uint32_t firstNode = resources->sourceLeafCount / 2; firstNode; firstNode /= 2)
						{
							id<MTLComputeCommandEncoder> reduceEncoder = stageCounters.encoder(commandBuffer, "source_power");
							[reduceEncoder setComputePipelineState:remasterSourcePowerReducePipelineState];
							[reduceEncoder setBuffer:resources->sourcePower offset:0 atIndex:0];
							[reduceEncoder setBytes:&firstNode length:sizeof(firstNode) atIndex:1];
							[reduceEncoder dispatchThreads:MTLSizeMake(firstNode, 1, 1)
								threadsPerThreadgroup:MTLSizeMake(256, 1, 1)];
							[reduceEncoder endEncoding];
						}
						id<MTLComputeCommandEncoder> bounceEncoder = stageCounters.encoder(commandBuffer, "indirect_transport");
						const uint32_t indirectBatchCount = (connectionCount + 7) / 8;
						const bool batchedIndirect = !measureGi && indirectBatchCount > 1 &&
							size_t(width) * height * indirectBatchCount * 16 <= 64 * 1024 * 1024 && !std::getenv("S9X_REMASTER_SERIAL_INDIRECT");
						if (batchedIndirect)
						{
							const size_t bytes = size_t(width) * height * indirectBatchCount * 16;
							if (!resources->directPartials || resources->directPartials.length < bytes)
								resources->directPartials = [metalDevice newBufferWithLength:bytes options:MTLResourceStorageModePrivate];
							if (!resources->directPartials) return false;
						}
						const auto indirectEncodeStarted = std::chrono::steady_clock::now();
						[bounceEncoder setComputePipelineState:batchedIndirect ? remasterBatchedIndirectPipelineState : remasterSampledIndirectPipelineState];
						[bounceEncoder setTexture:sourceTexture atIndex:0];
						[bounceEncoder setTexture:occlusionTexture atIndex:1];
						[bounceEncoder setTexture:surfaceTexture atIndex:2];
						[bounceEncoder setTexture:heightTexture atIndex:3];
						[bounceEncoder setTexture:participationTexture atIndex:4];
						[bounceEncoder setTexture:previousBounce atIndex:5];
						[bounceEncoder setTexture:indirectTextures[previous] atIndex:6];
						[bounceEncoder setTexture:bounceTextures[current] atIndex:7];
						[bounceEncoder setTexture:indirectTextures[current] atIndex:8];
						[bounceEncoder setTexture:visibilityBlocksTexture atIndex:10];
						[bounceEncoder setTexture:reflectanceTexture atIndex:11];
						[bounceEncoder setBuffer:resources->mesh offset:0 atIndex:3];
						[bounceEncoder setBuffer:sceneLightBuffer offset:0 atIndex:8];
						[bounceEncoder setBuffer:batchedIndirect ? resources->directPartials : resources->directSamples offset:0 atIndex:5];
						[bounceEncoder setBytes:&uniforms length:sizeof(uniforms) atIndex:0];
						[bounceEncoder setBuffer:resources->sourcePower offset:0 atIndex:1];
						[bounceEncoder setBytes:&resources->sourceLeafCount length:sizeof(uint32_t) atIndex:2];
						[bounceEncoder dispatchThreads:MTLSizeMake(width, height, batchedIndirect ? indirectBatchCount : 1)
							threadsPerThreadgroup:transportThreads];
						[bounceEncoder endEncoding];
						if (batchedIndirect)
						{
							id<MTLComputeCommandEncoder> reduce = stageCounters.encoder(commandBuffer, "indirect_reduce");
							[reduce setComputePipelineState:remasterReduceDirectPipelineState];
							[reduce setBuffer:resources->directPartials offset:0 atIndex:0];
							[reduce setBytes:&indirectBatchCount length:sizeof(indirectBatchCount) atIndex:1];
							[reduce setBytes:&uniforms length:sizeof(uniforms) atIndex:2];
							[reduce setTexture:bounceTextures[current] atIndex:0];
							[reduce setTexture:indirectTextures[current] atIndex:1];
							[reduce setTexture:sourceTexture atIndex:2];
							[reduce setTexture:reflectanceTexture atIndex:3];
							[reduce setTexture:indirectTextures[previous] atIndex:4];
							[reduce dispatchThreads:MTLSizeMake(width, height, 1) threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
							[reduce endEncoding];
						}
						indirectEncodeMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - indirectEncodeStarted).count();
						previousBounce = bounceTextures[current];
						if (measureGi && bounce < 16)
						{
							diagnosticBounceTextures[bounce] = [metalDevice newTextureWithDescriptor:radianceDescriptor];
							diagnosticIndirectTextures[bounce] = [metalDevice newTextureWithDescriptor:radianceDescriptor];
							id<MTLBlitCommandEncoder> diagnosticEncoder = [commandBuffer blitCommandEncoder];
							[diagnosticEncoder copyFromTexture:bounceTextures[current] sourceSlice:0 sourceLevel:0
								sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(width, height, 1)
								toTexture:diagnosticBounceTextures[bounce] destinationSlice:0 destinationLevel:0
								destinationOrigin:MTLOriginMake(0, 0, 0)];
							[diagnosticEncoder copyFromTexture:indirectTextures[current] sourceSlice:0 sourceLevel:0
								sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(width, height, 1)
								toTexture:diagnosticIndirectTextures[bounce] destinationSlice:0 destinationLevel:0
								destinationOrigin:MTLOriginMake(0, 0, 0)];
							[diagnosticEncoder endEncoding];
							diagnosticBounceCount = bounce + 1;
						}
					}
					finalIndirect = indirectTextures[transportBounceCount & 1];
				}
				if (lightingView == RemasterLightingView::Composite ||
					visibilityView ||
					lightingView == RemasterLightingView::DirectContribution ||
					lightingView == RemasterLightingView::IndirectContribution ||
					lightingView == RemasterLightingView::DirectAndIndirectContribution)
				{
					id<MTLComputeCommandEncoder> compositeEncoder = stageCounters.encoder(commandBuffer, "composite");
					const auto compositeEncodeStarted = std::chrono::steady_clock::now();
					[compositeEncoder setComputePipelineState:remasterCompositePipelineState];
					[compositeEncoder setTexture:sourceTexture atIndex:0];
					[compositeEncoder setTexture:directTexture atIndex:1];
					[compositeEncoder setTexture:finalDirect atIndex:2];
					[compositeEncoder setTexture:finalIndirect atIndex:3];
					[compositeEncoder setTexture:presentationTexture atIndex:4];
					[compositeEncoder setTexture:surfaceTexture atIndex:5];
					[compositeEncoder setBytes:&uniforms length:sizeof(uniforms) atIndex:0];
					[compositeEncoder setBuffer:sceneLightBuffer offset:0 atIndex:1];
					[compositeEncoder dispatchThreads:MTLSizeMake(width, height, 1)
						threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
					[compositeEncoder endEncoding];
					compositeEncodeMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - compositeEncodeStarted).count();
				}
			}
		}
		
		const id<MTLTexture> debugOutput = presentationTexture;
		// Selection is presentation-only and must never feed lighting albedo or radiance.
		if (highlights && highlightPitch >= static_cast<size_t>(width) && remasterHighlightPipelineState)
		{
			MTLTextureDescriptor *maskDescriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Unorm
				width:width height:height mipmapped:NO];
			maskDescriptor.usage = MTLTextureUsageShaderRead;
			id<MTLTexture> highlightMask = [metalDevice newTextureWithDescriptor:maskDescriptor];
			MTLTextureDescriptor *outputDescriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
				width:width height:height mipmapped:NO];
			outputDescriptor.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
			id<MTLTexture> highlightedTexture = [metalDevice newTextureWithDescriptor:outputDescriptor];
			if (!highlightMask || !highlightedTexture)
				return false;
			[highlightMask replaceRegion:MTLRegionMake2D(0, 0, width, height) mipmapLevel:0
				withBytes:highlights bytesPerRow:highlightPitch];
			id<MTLComputeCommandEncoder> highlightEncoder = [commandBuffer computeCommandEncoder];
			if (!highlightEncoder)
				return false;
			[highlightEncoder setComputePipelineState:remasterHighlightPipelineState];
			[highlightEncoder setTexture:presentationTexture atIndex:0];
			[highlightEncoder setTexture:highlightMask atIndex:1];
			[highlightEncoder setTexture:highlightedTexture atIndex:2];
			[highlightEncoder dispatchThreadgroups:MTLSizeMake((width + 7) / 8, (height + 7) / 8, 1)
				threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
			[highlightEncoder endEncoding];
			presentationTexture = highlightedTexture;
		}

		if (panelMetrics)
		{
			RemasterState &state = S9xRemasterState();
			std::lock_guard<std::mutex> metricsLock(state.performanceMetricsMutex);
			state.performanceMetrics.lightingPreparationMs =
				std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - lightingPreparationStarted).count();
			state.performanceMetrics.directEncodeMs = directEncodeMs;
			state.performanceMetrics.indirectEncodeMs = indirectEncodeMs;
			state.performanceMetrics.compositeEncodeMs = compositeEncodeMs;
			state.performanceMetrics.directEmitterCount = frameEmitterCount;
			state.performanceMetrics.directSampleCount = frameDirectSampleCount;
			state.performanceMetrics.directSphereCount = frameSphereCount;
			state.performanceMetrics.directSphereSampleCount = frameSphereSampleCount;
			state.performanceMetrics.directBatchSize = frameDirectBatchSize;
			state.performanceMetrics.directDepthEmitterCount = frameDepthEmitterCount;
			state.performanceMetrics.directEmitterSignature = frameEmitterSignature;
			state.performanceMetrics.directSourceBuildMs = sourceBuildMs;
		}

		// Notifications are composited only in the final presentation shader: no
		// albedo, transport, temporal accumulation or capture pixels are modified.
		id<MTLTexture> notificationTexture = nil;
		const int hasNotification = notification && notification->size() == requiredSize;
		if (hasNotification)
		{
			MTLTextureDescriptor *descriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
				width:width height:height mipmapped:NO];
			descriptor.usage = MTLTextureUsageShaderRead;
			notificationTexture = [metalDevice newTextureWithDescriptor:descriptor];
			if (!notificationTexture) return false;
			[notificationTexture replaceRegion:MTLRegionMake2D(0, 0, width, height) mipmapLevel:0
				withBytes:notification->data() bytesPerRow:width * 4];
		}

		// Only retained Metal objects and copied values cross this boundary. Frame
#ifdef REMASTER_OFFLINE_RENDERER
		debugLastPresentationTexture=presentationTexture;
#endif
		// pixels and temporary CPU fields have already been uploaded on the producer.
		CAMetalLayer *presentationLayer = metalLayer;
		id<MTLRenderPipelineState> presentationPipeline = metalPipelineState;
		const int presentationVideoMode = videoMode;
		const CGFloat presentationScale = metalLayer.contentsScale;
		const bool logFrameMetrics = std::getenv("S9X_REMASTER_FRAME_METRICS") != nullptr;
		const bool measureFrames = panelMetrics || logFrameMetrics;
		const RemasterBenchmarkTag benchmarkTag = GetRemasterBenchmarkTag();
		const auto stageNames = stageCounters.names;
		const id stageBuffer = stageCounters.buffer;
		const RemasterState::PerformanceMetrics benchmarkMetrics = benchmarkTag.measured || logFrameMetrics ?
			S9xRemasterGetPerformanceMetrics() : RemasterState::PerformanceMetrics{};
		const auto queuedAt = std::chrono::steady_clock::now();
		// Finish CPU setup before queue/drawable/GPU waits. Copy lineage into the
		// completion block; never read mutable latest-frame metrics for this trace.
		if(RemasterLightingTrace::activeScope() && RemasterLightingTrace::activeScope()->frame==trace)
			RemasterLightingTrace::activeScope()->stop();
		if(trace) { trace->spheres=frameSphereCount;trace->samples=frameDirectSampleCount+frameSphereSampleCount;trace->patches=framePatchCount; }
		const auto traceCopy=trace?*trace:RemasterLightingTrace::Frame{};
		RemasterLiveTrace::renderer(traceCopy,true);
		const double traceBeginUptime=[NSProcessInfo processInfo].systemUptime-(RemasterLightingTrace::now()-traceCopy.begin);
		const auto callbackGate = presentationCallbackGate;
		bool (^present)(void) = ^bool {
			@autoreleasepool {
				RemasterResourceSlotGuard queuedGuard(waitForCompletion ? -1 : resourceSlot);
				const auto drawableStart = std::chrono::steady_clock::now();
#ifdef REMASTER_OFFLINE_RENDERER
				id<CAMetalDrawable> drawable = nil;
#else
				id<CAMetalDrawable> drawable = [presentationLayer nextDrawable];
#endif
				const auto drawableEnd = std::chrono::steady_clock::now();
#ifndef REMASTER_OFFLINE_RENDERER
				if (!drawable)
				{
					RemasterLiveTrace::failed(traceCopy.id);
					return false;
				}
#endif
				MTLRenderPassDescriptor *renderPassDescriptor = [MTLRenderPassDescriptor renderPassDescriptor];
#ifdef REMASTER_OFFLINE_RENDERER
				MTLTextureDescriptor *offlineDescriptor=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:width height:height mipmapped:NO];
				offlineDescriptor.usage=MTLTextureUsageRenderTarget;
				renderPassDescriptor.colorAttachments[0].texture=[metalDevice newTextureWithDescriptor:offlineDescriptor];
#else
				renderPassDescriptor.colorAttachments[0].texture = drawable.texture;
#endif
				renderPassDescriptor.colorAttachments[0].loadAction = MTLLoadActionClear;
				renderPassDescriptor.colorAttachments[0].clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 1.0);
				id<MTLRenderCommandEncoder> renderEncoder =
					[commandBuffer renderCommandEncoderWithDescriptor:renderPassDescriptor];
				if (!renderEncoder)
				{
					RemasterLiveTrace::failed(traceCopy.id);
					return false;
				}
				renderEncoder.label = @"Snes9x render encoder";
				vector_uint2 viewportSize = { static_cast<unsigned int>(layerSize.width), static_cast<unsigned int>(layerSize.height) };
				[renderEncoder setViewport:(MTLViewport){0.0, 0.0, layerSize.width * presentationScale,
					layerSize.height * presentationScale, -1.0, 1.0}];
				[renderEncoder setRenderPipelineState:presentationPipeline];
				[renderEncoder setVertexBytes:verticies.data() length:sizeof(verticies) atIndex:0];
				[renderEncoder setVertexBytes:&viewportSize length:sizeof(viewportSize) atIndex:1];
				[renderEncoder setFragmentTexture:presentationTexture atIndex:0];
				[renderEncoder setFragmentTexture:notificationTexture atIndex:1];
				[renderEncoder setFragmentBytes:&presentationVideoMode length:sizeof(presentationVideoMode) atIndex:1];
				[renderEncoder setFragmentBytes:&hasNotification length:sizeof(hasNotification) atIndex:2];
				[renderEncoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6];
				[renderEncoder endEncoding];
#ifndef REMASTER_OFFLINE_RENDERER
				[commandBuffer presentDrawable:drawable];
#endif
				if (measureFrames || traceCopy.id)
				{
					const double submittedUptime = [NSProcessInfo processInfo].systemUptime;
					const double queuedMs = std::chrono::duration<double, std::milli>(drawableStart - queuedAt).count();
					const double drawableMs = std::chrono::duration<double, std::milli>(drawableEnd - drawableStart).count();
					const double presentationCpuMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-drawableEnd).count();
					[commandBuffer addCompletedHandler:^(id<MTLCommandBuffer> completed) {
						if (@available(macOS 10.15, *)) if(traceCopy.id) if(const char *path=std::getenv("S9X_REMASTER_LIGHTING_TRACE")) {
							static std::mutex traceMutex; std::lock_guard<std::mutex> guard(traceMutex);
							std::ofstream out(path,std::ios::app); out<<std::setprecision(15);
							auto completedTrace=traceCopy;
                            if (perRayDispatch.counters && completed.status==MTLCommandBufferStatusCompleted) {
                                const auto *counts=static_cast<const uint32_t *>(perRayDispatch.counters.contents);
                                uint64_t total=0,traced=0;
                                for (size_t i=0;i<256;++i) {
                                    total+=counts[i*6];traced+=counts[i*6+1];
                                    completedTrace.perRayReceiver+=counts[i*6+2];
                                    completedTrace.perRaySample+=counts[i*6+3];
                                    completedTrace.perRayAged+=counts[i*6+4];
                                    completedTrace.perRaySegment+=counts[i*6+5];
                                }
                                completedTrace.perRayTraced=traced;
                                completedTrace.perRayReused=total-traced;
                            }
                            RemasterLightingTrace::write(out,completedTrace,completed.GPUStartTime,completed.GPUEndTime,
								traceBeginUptime,submittedUptime,queuedMs,drawableMs,presentationCpuMs,
								width,height,frameSphereCount,frameDirectSampleCount+frameSphereSampleCount,framePatchCount,int(completed.status));
						}
						double gpuMs = 0.0;
						if (@available(macOS 10.15, *))
							if (completed.GPUEndTime > completed.GPUStartTime)
								gpuMs = (completed.GPUEndTime - completed.GPUStartTime) * 1000.0;
						const uint64_t dropped = droppedRemasterPresentations.exchange(0);
						std::vector<std::pair<std::string, double>> gpuStages;
						if (@available(macOS 11.0, *))
							if (stageBuffer && !stageNames.empty())
							{
								NSData *data = [stageBuffer resolveCounterRange:NSMakeRange(0, stageNames.size() * 2)];
								if (data.length == stageNames.size() * 2 * sizeof(MTLCounterResultTimestamp))
								{
									const auto *times = static_cast<const MTLCounterResultTimestamp *>(data.bytes);
									std::map<std::string, double> sums;
									for (size_t i = 0; i < stageNames.size(); i++)
										if (times[i * 2].timestamp != MTLCounterErrorValue && times[i * 2 + 1].timestamp != MTLCounterErrorValue &&
											times[i * 2 + 1].timestamp >= times[i * 2].timestamp)
											sums[stageNames[i]] += (times[i * 2 + 1].timestamp - times[i * 2].timestamp) / 1e6;
						for (const auto &stage : sums) gpuStages.push_back(stage);
							}
						}
						if (perRayDispatch.counters && completed.status==MTLCommandBufferStatusCompleted) {
                            const auto *counts=static_cast<const uint32_t *>(perRayDispatch.counters.contents);
                            uint64_t total=0,traced=0;
                            for (size_t i=0;i<256;++i) {total+=counts[i*6];traced+=counts[i*6+1];}
                            RemasterLiveTrace::perRay(traceCopy.id,traced,total-traced,counts);
                        }
                        RemasterLiveTrace::gpuStages(traceCopy.id, gpuStages);
						if (@available(macOS 10.15, *))
							RemasterLiveTrace::gpu(traceCopy.id,completed.GPUStartTime,completed.GPUEndTime,
								submittedUptime,queuedMs,drawableMs,presentationCpuMs,int(completed.status),traceBeginUptime);
						if(traceCopy.id && !gpuStages.empty())if(const char *path=std::getenv("S9X_REMASTER_LIGHTING_TRACE")) {
							static std::mutex stagesMutex;std::lock_guard<std::mutex> guard(stagesMutex);
							std::ofstream out(std::string(path)+".stages",std::ios::app);
							out<<"{\"frame_id\":"<<traceCopy.id<<",\"gpu_stages_ms\":{";
							for(size_t i=0;i<gpuStages.size();i++)out<<(i?",":"")<<'"'<<gpuStages[i].first<<"\":"<<gpuStages[i].second;
							out<<"}}\n";
						}
						if (benchmarkTag.measured)
						{
							RemasterBenchmarkSample sample;
							sample.tag = benchmarkTag;
							sample.metrics = benchmarkMetrics;
							sample.metrics.gpuFrameMs = gpuMs;
							sample.metrics.presentationQueueMs = queuedMs;
							sample.metrics.drawableMs = drawableMs;
							sample.metrics.droppedPresentations = dropped;
							sample.gpuStages = gpuStages;
							sample.completedTime = [NSProcessInfo processInfo].systemUptime;
							if (@available(macOS 10.15, *))
							{
								sample.submitToGpuMs = completed.GPUStartTime > submittedUptime ?
									(completed.GPUStartTime - submittedUptime) * 1000.0 : 0.0;
								sample.driverMs = completed.kernelEndTime > completed.kernelStartTime ?
									(completed.kernelEndTime - completed.kernelStartTime) * 1000.0 : 0.0;
							}
							RecordRemasterBenchmarkSample(sample);
						}
						if (panelMetrics)
						{
							RemasterState &state = S9xRemasterState();
							std::lock_guard<std::mutex> metricsLock(state.performanceMetricsMutex);
							state.performanceMetrics.presentationQueueMs = queuedMs;
							state.performanceMetrics.drawableMs = drawableMs;
							state.performanceMetrics.gpuFrameMs = gpuMs;
							state.performanceMetrics.gpuDirectMs = state.performanceMetrics.gpuIndirectMs = 0.0;
							state.performanceMetrics.gpuDirectionalMs = 0.0;
							state.performanceMetrics.gpuStageTimingsAvailable = !gpuStages.empty();
							for (const auto &stage : gpuStages)
							{
								if (stage.first == "direct_transport" || stage.first == "direct_reduce" || stage.first == "direct_directional") state.performanceMetrics.gpuDirectMs += stage.second;
								if (stage.first == "direct_directional") state.performanceMetrics.gpuDirectionalMs += stage.second;
								if (stage.first == "indirect_transport" || stage.first == "indirect_reduce") state.performanceMetrics.gpuIndirectMs += stage.second;
							}
							state.performanceMetrics.droppedPresentations = dropped;
						}
						if (logFrameMetrics)
							if (@available(macOS 10.15, *))
								NSLog(@"Remaster frame: queued=%.3fms drawable=%.3fms gpu=%.3fms dropped=%llu fields=%.3fms mesh=%.3fms setup=%.3fms sources=%.3fms emitters=%u samples=%u depth_emitters=%u phase=%016llx",
									queuedMs, drawableMs, gpuMs, static_cast<unsigned long long>(dropped),
									benchmarkMetrics.lightingFieldMs, benchmarkMetrics.lightingMeshMs,
									benchmarkMetrics.lightingPreparationMs, benchmarkMetrics.directSourceBuildMs,
									benchmarkMetrics.directEmitterCount, benchmarkMetrics.directSampleCount,
									benchmarkMetrics.directDepthEmitterCount,
									static_cast<unsigned long long>(benchmarkMetrics.directEmitterSignature));
					}];
					if (panelMetrics || traceCopy.id)
						if (@available(macOS 10.15.4, *))
						{
							RemasterLiveTrace::expectPresent(traceCopy.id);
							[drawable addPresentedHandler:^(id<MTLDrawable> presentedDrawable) {
								std::lock_guard<std::mutex> callbackLock(callbackGate->mutex);
								if (!callbackGate->active)
									return;
								const double presentedTime = presentedDrawable.presentedTime;
								if (presentedTime <= 0.0)
									return;
								RemasterLiveTrace::presented(traceCopy.id, presentedTime);
								if (!panelMetrics) return;
								RemasterState &state = S9xRemasterState();
								std::lock_guard<std::mutex> metricsLock(state.performanceMetricsMutex);
								if (state.performanceLastPresentedTime > 0.0 && presentedTime > state.performanceLastPresentedTime)
									state.performanceMetrics.presentedFps =
										1.0 / (presentedTime - state.performanceLastPresentedTime);
								state.performanceLastPresentedTime = presentedTime;
							}];
						}
				}
				// Publish only a completed result, before retiring this slot. Failed
				// drawable acquisition/encoding never reaches this handler.
				[commandBuffer addCompletedHandler:^(id<MTLCommandBuffer> completed) {
					if (resources) resources->directResultValid.store(publishDirectResult &&
						completed.status == MTLCommandBufferStatusCompleted);
				}];
				if (!waitForCompletion)
				{
					const int completedSlot = resourceSlot;
					[commandBuffer addCompletedHandler:^(id<MTLCommandBuffer>) {
						ReleaseRemasterResourceSlot(completedSlot);
					}];
					queuedGuard.disarm();
				}
				if (std::getenv("S9X_REMASTER_STAIR_LIGHT_TRACE"))
					[commandBuffer addCompletedHandler:^(id<MTLCommandBuffer> completed) {
						TraceRemasterStairPresentation(completed.status == MTLCommandBufferStatusCompleted ?
							"gpu_complete" : "gpu_error", width, height, resourceSlot);
					}];
				// presentationQueue is serial: publish only after commit, under the
				// same lock used by consumers. Later buffers on this queue execute
				// after the producer; Metal retains the immutable blit resources.
				{
					std::lock_guard<std::mutex> sharedLock(sharedDirectMutex);
					[commandBuffer commit];
					if (pendingSharedDirect && pendingSharedDirect->generation == sharedDirectGeneration)
						sharedDirectResult = pendingSharedDirect;
				}
				return true;
			}
		};
		if (!waitForCompletion)
		{
			// Slots bound queued + GPU work to three frames. Drawable starvation can
			// drop video frames, but can no longer stop emulation or audio production.
			resourceGuard.disarm();
			dispatch_async(presentationQueue, ^{ present(); });
			return true;
		}
		__block bool presented = false;
		dispatch_sync(presentationQueue, ^{ presented = present(); });
		if (!presented)
			return false;
		[commandBuffer waitUntilCompleted];
		if (lighting && commandBuffer.status == MTLCommandBufferStatusCompleted) {
			debugLastResourceSlot = resourceSlot;
			debugLastOutputTexture = debugOutput;
		}
		if(lighting && commandBuffer.status==MTLCommandBufferStatusCompleted)if(const char *dir=std::getenv("SHIFT_FIELDS_DUMP")) {
			static unsigned number=0;const std::string prefix=std::string(dir)+"/frame-"+std::to_string(number++);
			auto dump=[&](id<MTLTexture> texture,size_t bytes,const char *suffix) {
				std::vector<uint8_t> data(size_t(width)*height*bytes);
				[texture getBytes:data.data() bytesPerRow:width*bytes fromRegion:MTLRegionMake2D(0,0,width,height) mipmapLevel:0];
				std::ofstream out(prefix+suffix,std::ios::binary);out.write((const char*)data.data(),data.size());
			};
			dump(resources->output,4,".composite");dump(resources->direct,8,".direct");dump(resources->occlusion,2,".occlusion");
			dump(resources->heightField,8,".height");dump(resources->surface,16,".surface");dump(resources->emission,4,".emission");
			dump(resources->participation,2,".participation");dump(resources->reflectance,16,".reflectance");dump(resources->oppositeFacing,1,".opposite");
			std::ofstream out(prefix+".mesh",std::ios::binary);out.write((const char*)resources->mesh.contents,size_t(width)*height*sizeof(RemasterSurfaceMesh::Cell));
		}
		// Opt-in synchronous replay diagnostics only. Never read GPU textures back
		// during ordinary gameplay or timing; callers own/clean the output folder.
		if (lighting && commandBuffer.status == MTLCommandBufferStatusCompleted)
			if (const char *directory = std::getenv("S9X_REMASTER_FRAME_OUTPUTS")) {
				static unsigned number = 0;
				const std::string prefix = std::string(directory) + "/frame-" + std::to_string(number++);
				auto dump = [&](id<MTLTexture> texture, size_t stride, const char *suffix) {
					std::vector<uint8_t> bytes(size_t(width)*height*stride);
					[texture getBytes:bytes.data() bytesPerRow:width*stride fromRegion:MTLRegionMake2D(0,0,width,height) mipmapLevel:0];
					std::ofstream output(prefix+suffix,std::ios::binary);
					output.write(reinterpret_cast<const char *>(bytes.data()),bytes.size());
				};
				dump(resources->output,4,".composite"); dump(resources->direct,8,".direct");
				dump(resources->occlusion,2,".occlusion"); dump(resources->heightField,8,".height");
				dump(resources->surface,16,".surface"); dump(resources->emission,4,".emission");
				dump(resources->participation,2,".participation");
				std::ofstream output(prefix+".mesh",std::ios::binary);
				output.write(reinterpret_cast<const char *>(resources->mesh.contents),size_t(width)*height*sizeof(RemasterSurfaceMesh::Cell));
			}
		if (wroteDirectSnapshot && commandBuffer.status == MTLCommandBufferStatusCompleted)
		{
			id<MTLTexture> direct = resources->directResult;
			NSMutableData *data = [NSMutableData dataWithLength:size_t(width) * height * 8];
			[direct getBytes:data.mutableBytes bytesPerRow:width * 8
				fromRegion:MTLRegionMake2D(0, 0, width, height) mipmapLevel:0];
			NSString *directory = [NSString stringWithUTF8String:std::getenv("S9X_REMASTER_DIRECT_SNAPSHOT")];
			if (![data writeToFile:[directory stringByAppendingPathComponent:@"direct-result.bin"] atomically:YES])
				NSLog(@"Remaster Direct result snapshot write failed: %@", directory);
		}
		if (measureGi && diagnosticDirectTexture)
		{
			if (commandBuffer.status != MTLCommandBufferStatusCompleted)
				NSLog(@"Remaster GI metrics unavailable: %@", commandBuffer.error);
			else
			{
				NSLog(@"Remaster GI config: bounces=%u roughness=%.6g camera=(%.6g, %.6g, %.6g) original=%.6g connections=%u",
					unsigned(indirectBounceCount), indirectRoughness, normalizedCameraDirection.x,
					normalizedCameraDirection.y, normalizedCameraDirection.z,
					originalSceneContribution, unsigned(samplesPerFrame));
				if (lights)
					for (size_t lightIndex = 0; lightIndex < lights->size(); lightIndex++)
					{
						const RemasterGpuLight &light = (*lights)[lightIndex];
						NSLog(@"Remaster GI light %zu: position=(%.3f, %.3f, %.3f) color=(%.6g, %.6g, %.6g) intensity=%.6g radius=%.6g",
							lightIndex, light.position.x, light.position.y, light.position.z, light.color.x, light.color.y,
							light.color.z, light.intensity, light.radius);
					}
				const RemasterRadianceMetrics directMetrics = MeasureRemasterRadiance(diagnosticDirectTexture);
				LogRemasterRadianceMetrics("direct", 0, directMetrics);
				for (uint32_t stage = 0; stage < 3; stage++)
				{
					const RemasterRadianceMetrics stageMetrics = MeasureRemasterRadiance(diagnosticStageTextures[stage]);
					const char *labels[] = { "distance", "cosine", "visible" };
					LogRemasterRadianceMetrics(labels[stage], 1, stageMetrics);
				}
				RemasterRadianceMetrics previousAccumulated;
				for (uint32_t bounce = 0; bounce < diagnosticBounceCount; bounce++)
				{
					const RemasterRadianceMetrics outgoing = MeasureRemasterRadiance(diagnosticBounceTextures[bounce]);
					const RemasterRadianceMetrics accumulated = MeasureRemasterRadiance(diagnosticIndirectTextures[bounce]);
					LogRemasterRadianceMetrics("bounce", bounce + 1, outgoing);
					LogRemasterRadianceMetrics("accumulated", bounce + 1, accumulated, &previousAccumulated);
					previousAccumulated = accumulated;
				}
			}
		}
	}
	return true;
}

void S9xTextMode (void)
{
	return;
}

void S9xGraphicsMode (void)
{
	return;
}
