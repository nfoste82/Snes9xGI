# SNES Modern Lighting Project - Technical Handoff

**Owner:** Nic  
**Primary implementation target:** A fork of Snes9x, initially on macOS/Metal  
**First content target:** One controlled gameplay scene from *The Legend of Zelda: A Link to the Past*  
**Secondary target:** *Super Metroid*  
**Document purpose:** Give a new coding agent enough context, decisions, design detail, and sequencing to begin implementation without replaying the original research conversation.  
**Last updated:** 2026-09-20

---

## 1. Executive summary

The project aims to add modern, real-time lighting to original SNES games while preserving the original game logic, timing, audio, and PPU behavior. The intended result is not a generic screen shader and not a rewrite of Zelda or Super Metroid in a modern engine. It is a native enhancement pipeline in which Snes9x continues to execute the game and produce the authoritative SNES image, while an instrumented rendering path emits enough semantic data to support direct lighting, soft shadows, emissive materials, and eventually 2D/2.5D global illumination.

The recommended architecture is:

```text
Original ROM
    |
    v
Snes9x emulation core
    |
    +-- CPU, APU, DMA, PPU state, timing
    |
    v
Existing Snes9x software PPU renderer
    |
    +-- authoritative original framebuffer
    +-- visible-pixel metadata sidecars
    +-- tile and sprite instance stream
    +-- semantic lights and occluders
    |
    v
Platform-neutral RemasterFrame
    |
    v
macOS Metal backend
    |
    +-- upload original color and metadata
    +-- build occlusion/distance representation
    +-- direct light and shadow passes
    +-- diffuse GI pass
    +-- HDR composite and presentation
    |
    v
Final enhanced image
```

The key architectural decision is to **augment the existing PPU renderer rather than replace it initially**. Snes9x already handles color math, main/sub screens, clipping windows, mosaics, priority interactions, interlace, pseudo-hires, HDMA-driven raster effects, and game-specific rendering tricks. Reimplementing these before testing the lighting idea would create years of unrelated work and new correctness problems.

The first milestone should therefore be intentionally modest:

1. Build and run an unmodified Snes9x fork.
2. Add a runtime-disabled remaster subsystem that changes no pixels.
3. Trace one ALTTP dungeon frame through the background, sprite, tile-cache, and pixel-winning paths.
4. Generate a visible `SurfaceId`/`LayerId` debug buffer that exactly follows Snes9x visibility.
5. Recognize a small set of tiles by decoded-content hash.
6. Author metadata for one room: floor, wall, door, torch, Link, and one prop.
7. Add one point light and hard/soft shadows in Metal.
8. Only after that image is stable, compare GI techniques and introduce height-aware transport.

The initial research question is not “Can every SNES game be automatically remastered?” It is:

> Does modern, height-aware lighting look compelling on original SNES pixel art when the renderer has reliable semantic information?

Answer that question before building a generalized authoring ecosystem.

---

## 2. Project goals

### 2.1 Primary goals

- Run original SNES game code with normal emulator fidelity.
- Preserve an unmodified, pixel-correct Snes9x output as the visual authority and fallback.
- Extract structural rendering information before it is lost in the final RGB framebuffer.
- Associate SNES tiles and sprites with authored material, geometry, emission, and light metadata.
- Support moving lights and emissive effects that follow actual game objects without requiring game-code changes in common cases.
- Render direct lighting, shadows, and diffuse indirect illumination on the host GPU.
- Use a 2.5D representation where it materially improves shadows and material response.
- Keep scene extraction independent of Metal so other backends remain possible.
- Build toward a usable authoring workflow instead of requiring hand-edited low-level mappings forever.

### 2.2 Non-goals for the first prototype

- Replacing the entire Snes9x software PPU with a GPU PPU.
- Supporting every SNES game or every PPU feature in enhanced mode.
- Making a ROM hack that runs on original hardware.
- Rewriting ALTTP or Super Metroid in Unity, Godot, Unreal, or a custom engine.
- Shipping high-resolution replacement art.
- Supporting widescreen, motion interpolation, or high-refresh gameplay.
- Solving perfect optical transparency, refraction, or glossy multi-bounce path tracing.
- Automatically inferring all material and geometry semantics from pixels.
- Implementing perfect ROM-to-VRAM provenance before content hashing has shown concrete failure cases.
- Building a full standalone authoring application before the rendering hypothesis is proven.

### 2.3 Artistic target

The most promising initial look is:

> Pixel-perfect original geometry and animation, combined with continuous modern illumination.

The original sprite and tile art should remain recognizable and crisp. Lighting can be smooth internally, but the project should deliberately test multiple final presentation styles:

- Smooth HDR lighting over nearest-neighbor pixel art.
- Lighting quantized to a limited number of intensity bands.
- Ordered or blue-noise dithering of the final illumination.
- Native-resolution lighting versus 2× lighting downsampled to the original grid.

The project should preserve the ability to compare each enhanced output with the exact original frame.

---

## 3. Why Snes9x is the recommended base

### 3.1 Feasibility assessment

Snes9x is structurally well suited to this project because its software renderer retains semantic state while drawing. It does not begin and end with an opaque framebuffer. The rendering path knows which background or object is being drawn, which tile and palette are involved, what the current priority values are, and which pixel wins the existing PPU visibility test.

Relevant upstream files include:

- [`gfx.cpp`](https://github.com/snes9xgit/snes9x/blob/master/gfx.cpp): background, object, screen, priority, main/sub-screen, and composition orchestration.
- [`tile.cpp`](https://github.com/snes9xgit/snes9x/blob/master/tile.cpp): tile conversion/cache selection and tile drawing infrastructure.
- [`tileimpl.h`](https://github.com/snes9xgit/snes9x/blob/master/tileimpl.h): templated tile rasterization support.
- [`tileimpl-n1x1.cpp`](https://github.com/snes9xgit/snes9x/blob/master/tileimpl-n1x1.cpp): normal-resolution per-pixel depth/visibility decision.
- [`gfx.h`](https://github.com/snes9xgit/snes9x/blob/master/gfx.h): graphics state and renderer declarations.
- [`ppu.h`](https://github.com/snes9xgit/snes9x/blob/master/ppu.h): PPU and object state.
- [`macosx/mac-render.mm`](https://github.com/snes9xgit/snes9x/blob/master/macosx/mac-render.mm): existing macOS Metal presentation path.
- [`macosx/shaders.metal`](https://github.com/snes9xgit/snes9x/blob/master/macosx/shaders.metal): current simple fullscreen Metal shaders.

Upstream currently allocates `GFX.ZBuffer` and `GFX.SubZBuffer` and routes background/object drawing through priority values. The normal 1× tile path contains a winning-pixel decision conceptually equivalent to:

```cpp
if (incomingDepth > destinationDepth && pixelIsOpaque)
{
    destinationColor = CalculatePpuColor(...);
    destinationDepth = resultingDepth;
}
```

That point is the most important low-level hook. If remaster metadata is written only when the corresponding color pixel wins, the metadata automatically follows the same visibility behavior as the original PPU rendering path.

### 3.2 What Snes9x should continue to own

The stock renderer should remain responsible for:

- Background and sprite priority.
- Main and sub screens.
- SNES color math.
- Window masking and clipping.
- Mosaics.
- Interlace and pseudo-hires behavior.
- Scanline/raster effects and HDMA-visible state.
- Mode-specific PPU rules.
- The final reference image.

The remaster subsystem should initially observe and annotate those decisions. It should not attempt to duplicate them.

### 3.3 License constraint

Snes9x publishes source and permits modification and distribution for non-commercial purposes, subject to its license and notices. Its license is not an OSI-style permissive open-source license because it restricts commercial use. This is compatible with the personal, non-commercial research project described here, but the license must be preserved and reviewed before distributing binaries or source. See the upstream [`LICENSE`](https://github.com/snes9xgit/snes9x/blob/master/LICENSE).

This document is technical guidance, not legal advice. The project must not distribute game ROMs or extracted copyrighted game assets.

---

## 4. Evidence from related projects

### 4.1 PixelRamp

[PixelRamp SNES Remaster Toolkit](https://github.com/Artificial-Age/PixelRamp-SNES-Remaster-Toolkit) is the strongest public existence proof for the recommended interception strategy.

Its published README says it runs inside a patched Snes9x rather than as a screenshot filter. The described local project contains:

- A fork of Snes9x 1.63.
- A D3D11 GPU analysis/compute core.
- A separate authoring application.
- Palette-aware upscale.
- Bloom and distance-based light casting.
- Optional layer-Z behavior.
- Per-object sprite rules for lights such as lamps and muzzle flashes.

The implementation is not publicly available at the time of this handoff; the repository is currently a placeholder. Therefore:

- Treat PixelRamp as evidence that the architecture is practical.
- Do not design the project around unreleased APIs or assume its eventual source will match this fork.
- Revisit the repository periodically because released code could save substantial implementation time.
- Note the authoring split: emulator host + GPU core + artist-facing tool. That division is likely correct long-term even if the first prototype keeps everything in-process.

PixelRamp reportedly uses tile/sprite recognition and per-game rules. That supports starting with content hashes and authored profiles rather than waiting for perfect ROM provenance.

### 4.2 Super ZSNES

[Super ZSNES](https://www.zsnes.com/) is the closest architectural comparison, but not currently a suitable base for independent development.

Its public material describes:

- A GPU-powered PPU.
- Per-game enhancement data.
- High-resolution replacement art.
- Texture and normal maps.
- Widescreen support where games permit it.
- Height-mapped 3D data for perspective-style Mode 7.
- Game-specific enhancement work, including ALTTP.

This strongly validates the larger concept: a modern emulator can preserve game execution while interpreting PPU structures as richer GPU-renderable assets. Its normal-map and per-game enhancement features imply some form of stable asset-identification and authoring workflow.

However, Super ZSNES is publicly distributed as a proprietary/binary product, and no general shader, render-pass, or plugin API has been identified that would permit adding this GI pipeline. Nic has attempted contact without a response. The project should therefore proceed as follows:

- Do not block on Super ZSNES access.
- Do not reverse engineer or patch its proprietary binary.
- Treat it as a product/architecture reference.
- Re-evaluate only if its developers publish source, a rendering plugin API, or an authoring format that can legally be extended.

The important comparison is:

| Question | Super ZSNES | Proposed Snes9x fork |
|---|---|---|
| GPU-oriented PPU/enhancement architecture | Yes | Not initially; software PPU remains authoritative |
| Per-game enhancement metadata | Yes | To be designed |
| Normal maps | Yes | Planned |
| Height data | Mode 7-focused publicly | Planned for ordinary BG/OBJ content |
| Custom GI renderer access | Not publicly documented | Full control |
| Source available for extension | No | Yes, non-commercial license |
| Engineering risk | Access/extensibility | Instrumentation and authoring workload |

### 4.3 Alternative bases

[`snesrev/zelda3`](https://github.com/snesrev/zelda3) is a complete C reimplementation of ALTTP that still uses a software PPU implementation. It is playable from start to finish and has asset extraction, replay, comparison, and debugging facilities. It may be useful as:

- A reference for game semantics.
- A faster game-specific testbed if Snes9x instrumentation becomes unexpectedly difficult.
- A source of room/object knowledge for later ALTTP-specific adapters.
- A validation oracle for known scripted sequences.

It is not the recommended primary base because the current objective is to develop an approach reusable beyond one game, and Snes9x already exposes enough useful renderer state.

Static recompilation projects are also relevant, but they do not remove the need for a rich PPU/material/geometry layer. They add build and game-specific reverse-engineering complexity without improving the first lighting experiment. Defer them unless a future target requires native recompilation for reasons unrelated to rendering.

---

## 5. Architectural decisions

### Decision A — Treat the emulator as a game virtual machine

Running game logic under emulation does not constrain the renderer to SNES capabilities. The emulator core can execute CPU, APU, DMA, timers, and game code while the host application uses Metal or another modern graphics API. SNES CPU emulation is cheap relative to modern GI.

### Decision B — Instrument before replacing

Do not replace the software PPU in the prototype. Add observability and sidecar outputs to the existing renderer.

### Decision C — Preserve two scene representations

The system needs both:

1. **Visible G-buffer:** Which semantic surface produced each visible final pixel?
2. **Lighting scene:** Which tiles, sprites, emitters, and occluders exist in or near the scene, including objects outside the viewport or behind other pixels?

These solve different problems. The visible G-buffer is used for receiving light and material evaluation. The lighting scene is used for casting/blocking light.

### Decision D — Separate PPU priority from physical depth

SNES BG/OBJ priority is a compositing rule, not a trustworthy physical Z coordinate. Preserve it for the original image, but create separate semantic values such as `lightingLayer`, `zMin`, `zMax`, and `surfaceClass`.

### Decision E — Start with authored semantics

Do not attempt automatic material/geometry inference as a prerequisite. A small authored profile for one room is enough to prove the concept.

### Decision F — Use content hashing first; add provenance only when needed

Decoded tile-content hashes are the simplest practical identity. VRAM provenance is a promising later solution for ambiguous or unstable identities, but should not delay the prototype.

### Decision G — Target Metal first, keep extraction platform-neutral

The scene-extraction API and material profile format must not include Metal objects or Metal-specific types. Metal consumes a plain `RemasterFrame` at the frontend boundary.

### Decision H — Always keep a stock-render fallback

Enhanced rendering must be disableable globally and selectively. Unknown scenes, special effects, menus, Mode 7, or unsupported PPU cases must remain playable using the original output.

---

## 6. Proposed subsystem boundaries

Keep the fork maintainable by isolating the feature rather than spreading remaster assumptions throughout PPU code.

```text
Snes9x core
|
+-- Existing PPU renderer
|   +-- minimal hook calls only
|
+-- remaster/
|   +-- remaster_types.h
|   +-- remaster_context.h/.cpp
|   +-- remaster_frame.h/.cpp
|   +-- remaster_hash.h/.cpp
|   +-- remaster_profile.h/.cpp
|   +-- remaster_debug.h/.cpp
|   +-- remaster_capture.h/.cpp
|
+-- macosx/
    +-- existing frontend
    +-- remaster_metal.h/.mm
    +-- remaster_shaders.metal
```

Exact filenames should follow the fork’s local conventions after inspection. The principle matters more than the names:

- Core hooks describe draws and winning pixels.
- The remaster core resolves identities and produces platform-neutral frame data.
- The Metal layer uploads and renders that data.
- Profile parsing and authored content do not live inside `gfx.cpp`.

### 6.1 Runtime feature controls

At minimum provide:

```text
Remaster.Enabled
Remaster.DebugView
Remaster.ProfilePath
Remaster.LightingEnabled
Remaster.GIEnabled
Remaster.FallbackOnUnknown
```

When `Remaster.Enabled == false`, the hook overhead should be negligible and output must match upstream.

---

## 7. Snes9x integration points

The exact call graph must be confirmed against the forked revision. Do not assume line numbers remain stable. The following responsibilities are the intended hooks.

### 7.1 Frame begin/end

At the beginning of each rendered frame:

- Clear or rotate visible metadata buffers.
- Clear instance/light lists.
- Capture viewport and PPU mode information.
- Increment a stable frame serial.
- Preserve the previous frame only if temporal experiments require it.

At frame end:

- Finalize IDs and compact instance data.
- Resolve authored semantic rules.
- Generate light instances.
- Hand an immutable `RemasterFrame` to the frontend.
- Optionally write a capture package for offline replay.

The initial implementation can use synchronous ownership. Later, use double/triple buffering to prevent emulation and Metal from sharing mutable data.

### 7.2 Background draw setup

`DrawBackground()` and related variants have enough context to populate a current draw descriptor containing:

- Background index.
- Tilemap entry and tile number.
- Palette selection.
- Priority bit/value.
- Horizontal and vertical flips.
- Tilemap coordinates.
- Screen position.
- Scroll offsets.
- Tile size and bit depth.
- VRAM tile source address or cache index.
- Main/sub-screen target.

The draw descriptor should be pushed into a small thread-local/global renderer context immediately before existing tile draw calls. Avoid allocating per tile.

### 7.3 Object/sprite draw setup

`DrawOBJS()` can provide:

- OAM sprite index.
- `HPos` and `VPos`.
- Base tile/name.
- Priority.
- Palette.
- Size.
- Horizontal/vertical flips.
- Constituent 8×8 tile identity and offset within the larger object.
- Main/sub-screen target.

Preserve both levels:

- A logical `SpriteInstance` for the OAM object.
- Its constituent tile draws for visible-pixel ownership and per-piece art metadata.

This avoids forcing every animated character to be authored as unrelated 8×8 fragments.

### 7.4 Tile conversion/cache

Snes9x selects 2-, 4-, and 8-bit tile converters and caches decoded palette indices. This is the preferred first location for tile content hashing because:

- SNES planar data has already been decoded.
- The hash can ignore palette color values.
- Identical art under different palettes can retain one base identity.
- The hash is calculated when the cached tile changes, not for every draw.

Suggested hash payload:

```text
hashVersion
sourceKind = decoded_snes_tile
bitDepth
logicalWidth
logicalHeight
decoded palette-index bytes
```

Do not include current screen position, priority, palette colors, or flips in the base content hash. Canonicalization of flips can be considered later, but the simplest first version should hash the unflipped decoded tile and carry flips as instance attributes.

Use a stable, explicitly versioned 64- or 128-bit hash. Hash collisions are unlikely but must be diagnosable; profile entries should optionally store the decoded tile bytes or a secondary checksum.

### 7.5 Winning-pixel hook

The normal-resolution tile renderer’s depth test is the highest-value hook. On an opaque winning pixel, write a compact visible-surface reference alongside the color/depth write.

Avoid looking up the full material or writing large structs per pixel. A fast path might write only:

```cpp
VisiblePixel
{
    uint32_t surfaceId;
    uint16_t instanceId;
    uint8_t  sourceLayer;
    uint8_t  flags;
};
```

The GPU or frame-finalization step can derive material data by indexing tables.

Important: Snes9x has multiple render variants for normal, clipped, mosaic, hi-res, Mode 7, and color-math paths. The first milestone may target the common 1× path, but the instrumentation design must catalog every renderer that can produce visible pixels. Unsupported paths should be explicit rather than silently producing stale metadata.

### 7.6 Main/sub screen and color math

The first prototype should use the final authoritative original color framebuffer for albedo/reference color while recording semantic ownership from the primary visible path.

Do not assume that a single pre-color-math winning surface explains every final pixel. SNES output can combine main and sub screens. Plan for:

- `mainSurfaceId`
- `subSurfaceId`
- a compact color-math mode/flag

However, implement these only when a target scene requires them. A simpler first room may use a single visible surface reference and mark pixels affected by complex composition as “reference-color only.”

---

## 8. Proposed data model

The following types are design sketches. Adapt integer sizes and ownership after measuring actual counts and renderer behavior.

### 8.1 Stable identifiers

```cpp
using FrameSerial  = uint64_t;
using SurfaceId    = uint32_t;
using InstanceId   = uint32_t;
using MaterialId   = uint16_t;
using AssetGroupId = uint32_t;
using LightRuleId  = uint16_t;

struct TileContentId
{
    uint64_t hash;
    uint16_t hashVersion;
    uint8_t bitDepth;
    uint8_t reserved;
};
```

### 8.2 Draw context

```cpp
enum class RemasterSourceType : uint8_t
{
    Backdrop,
    Background,
    Object,
    Mode7,
    Unknown
};

struct RemasterDrawContext
{
    RemasterSourceType sourceType;
    TileContentId tileContent;

    uint16_t tileNumber;
    uint16_t paletteId;
    uint16_t vramAddress;
    uint16_t oamIndex;

    uint8_t bgIndex;
    uint8_t ppuPriority;
    uint8_t bitDepth;
    uint8_t flags;

    int16_t screenX;
    int16_t screenY;
    int16_t tilemapX;
    int16_t tilemapY;

    InstanceId instanceId;
    SurfaceId surfaceId;
};
```

Flags should include flips, main/sub target, and special-path markers. Do not use the draw context itself as a persistent profile key; it contains frame-local and unstable values.

### 8.3 Tile instance

```cpp
struct TileInstance
{
    InstanceId id;
    TileContentId contentId;
    AssetGroupId assetGroupId;
    MaterialId materialId;

    int16_t worldX;
    int16_t worldY;
    int16_t screenX;
    int16_t screenY;

    uint16_t paletteId;
    uint16_t vramAddress;

    uint8_t sourceType;
    uint8_t bgIndex;
    uint8_t ppuPriority;
    uint8_t flags;

    float zMin;
    float zMax;
};
```

“World” coordinates may initially be a camera-relative expanded tilemap coordinate system. Do not claim stable game-world coordinates until the adapter can prove them.

### 8.4 Sprite instance

```cpp
struct SpriteInstance
{
    InstanceId id;
    AssetGroupId assetGroupId;
    MaterialId materialId;

    int16_t screenX;
    int16_t screenY;
    uint16_t width;
    uint16_t height;

    uint16_t oamIndex;
    uint16_t paletteId;
    uint8_t ppuPriority;
    uint8_t flags;

    uint32_t firstTileInstance;
    uint16_t tileInstanceCount;

    float zMin;
    float zMax;
};
```

An OAM index is frame-local and can be reused. It is useful for grouping and debugging, not as a long-lived semantic identity.

### 8.5 Material definition

```cpp
enum class SurfaceClass : uint8_t
{
    Unclassified,
    Floor,
    WallFace,
    WallTop,
    Character,
    Prop,
    Vegetation,
    Water,
    Effect,
    SkyBackground,
    UserInterface
};

struct MaterialDefinition
{
    MaterialId id;
    SurfaceClass surfaceClass;

    float roughness;
    float metalness;
    float specularLevel;
    float opacity;
    float transmission;
    float occlusionStrength;

    float zMin;
    float zMax;

    uint32_t normalMapIndex;
    uint32_t heightMapIndex;
    uint32_t emissionMapIndex;
    uint32_t occlusionMapIndex;

    uint32_t flags;
};
```

Use practical defaults. Most SNES assets should begin as non-metallic, moderately rough, opaque diffuse surfaces. Avoid requiring artists to understand a full PBR parameter set for every tile.

### 8.6 Light instance

```cpp
enum class LightType : uint8_t
{
    Point,
    Spot,
    Line,
    AreaApproximation
};

struct RemasterLight
{
    LightType type;
    InstanceId sourceInstanceId;

    float x;
    float y;
    float z;

    float radius;
    float intensity;
    float colorLinear[3];

    float direction[2];
    float coneAngle;

    uint32_t flags;
};
```

Light positions attached to flipped assets may need authored anchor transforms.

### 8.7 Frame packet

```cpp
struct RemasterFrame
{
    FrameSerial serial;
    uint16_t width;
    uint16_t height;
    uint16_t domainWidth;
    uint16_t domainHeight;

    const uint32_t *visibleSurfaceIds;
    const uint16_t *visibleInstanceIds;
    const uint8_t *visibleLayerIds;
    const uint8_t *visibleFlags;

    Span<TileInstance> tileInstances;
    Span<SpriteInstance> spriteInstances;
    Span<MaterialDefinition> materials;
    Span<RemasterLight> lights;
};
```

The final implementation should use owned buffers with clear lifetime guarantees rather than raw pointers. This sketch emphasizes packet contents.

---

## 9. Visible G-buffer design

### 9.1 Purpose

The visible G-buffer answers:

> Which semantic surface produced this visible pixel, and how should that surface receive light?

It is not the complete lighting scene and should not be expected to provide offscreen or hidden occluders.

### 9.2 Recommended staged formats

Do not begin by allocating every possible channel. Build incrementally.

#### Stage 1 — Identity/debug

```text
OriginalColor      existing Snes9x output
SurfaceId          R32_UINT or CPU uint32
InstanceId         R16_UINT if counts permit
LayerAndFlags      packed R8/R16
```

#### Stage 2 — Material lookup

```text
MaterialId         R16_UINT, or derived from SurfaceId table
Normal             RG16_SNORM, reconstructed Z
Height/Z           R16_FLOAT or table-driven
Emission           compact HDR texture or table + authored mask
```

#### Stage 3 — Advanced optical data

```text
Occlusion          R8_UNORM
Transmission       R8_UNORM
Roughness/Metal    packed channels
Motion/History     only if a temporal method requires it
```

Prefer table indirection to wide per-pixel buffers where possible. For example, a pixel can store `SurfaceId`, while `SurfaceId -> MaterialId -> material constants/textures` is resolved on the GPU.

### 9.3 Resolution

Start at the actual Snes9x rendering resolution. Do not assume every frame is exactly 256×224; Snes9x supports other widths/heights and double-width paths. The ALTTP prototype can constrain itself to the ordinary target mode, but buffer dimensions must come from the frame.

Suggested experiments:

```text
semantic buffers     native SNES resolution
occlusion field      native or 2x
GI/radiance field    native or 2x
final presentation   drawable resolution
```

There is no initial reason to trace GI at an 8× presentation resolution. PixelRamp’s 8× enhancement approach is useful for its visual goals but should not be treated as a requirement here.

### 9.4 Normal and height maps

An authored 8×8 tile can have correspondingly tiny auxiliary textures:

```text
normal:      8x8, tangent/scene-space convention defined globally
height:      8x8, normalized within authored zMin/zMax
emission:    8x8 HDR mask/color
occlusion:   8x8 blocker mask or coverage
material:    constant or per-pixel selector
```

Height reconstruction is a per-asset, non-destructive choice. The profile stores
the same 64 authored height samples regardless of whether the asset selects
`nearest` or `linear` sampling. `nearest` treats the samples as discrete cells
and remains the default for steps, ledges, and pixel-shaped geometry. `linear`
reconstructs a continuous surface between pixel-center samples at render time
and derives geometric normals from that surface. Changing the sampling mode must
not resample or otherwise modify the authored values, so an author can switch
back to discrete reconstruction without losing data.

Linear reconstruction may cross a tile edge only when the neighboring instances
are compatible parts of the same continuous surface. Otherwise sampling clamps
at the asset edge so floors, walls, overlapping layers, and unrelated screen
neighbors are not accidentally joined. Authored normal maps remain an independent
future shading layer and must not replace the geometric surface used for ray
intersection and shadow silhouettes. Occlusion coverage is also independent and
is not implicitly smoothed when height interpolation is enabled.

The transform for H/V flips must apply consistently to every auxiliary map. Horizontal flipping must invert the appropriate normal component; vertical flipping must invert its corresponding component.

### 9.5 HUD/UI

The HUD should normally bypass world lighting and be composited last. Define semantic categories such as:

```text
World
Foreground
Character
Effect
UserInterface
Unclassified
```

Do not rely solely on BG number. Games may place UI and world content on the same PPU layer in different contexts. Allow profile rules or a game adapter to refine classification.

---

## 10. Lighting scene and world domain

### 10.1 Why the G-buffer is insufficient

A wall immediately outside the screen may block light. A torch just offscreen may illuminate the viewport. A hidden object can cast a shadow without producing a visible pixel. Therefore lighting transport needs a scene assembled from tilemaps and OAM instances, not only final visible pixels.

### 10.2 Initial domain

Start with:

```text
viewport + 128 source pixels of padding on each side
```

This is a heuristic, not a permanent requirement. Later choices include:

- One or two screen widths of padding.
- The entire current room for room-based games.
- A game-specific streaming region.

The first ALTTP room may be represented as a manually bounded room domain if extracting offscreen tilemaps generically takes too long.

### 10.3 Instance-to-geometry conversion

For v0, use simple primitives derived from authored surface classes:

- Floor: receiver plane, not an occluder.
- Wall face: vertical occluder with `zMin`/`zMax`.
- Wall top: elevated receiver plane.
- Character/prop: masked vertical billboard or occupancy column.
- Torch/flame: non-occluding emissive mask plus point/area light.
- UI: excluded.

Do not generate millions of tiny triangles. Use tile masks, occupancy grids, and simple height intervals that suit a 2D acceleration structure.

---

## 11. Asset and tile recognition strategy

### 11.1 Problem statement

A VRAM tile number is not a stable semantic asset ID. Games regularly:

- DMA new graphics into the same VRAM slot.
- Animate by replacing tile data.
- Reuse a tile under different palettes.
- Reuse identical art for different semantic purposes.
- Flip tiles.
- Assemble large objects from multiple 8×8 pieces.
- Generate or decompress graphics at runtime.

Recognition therefore needs layers of specificity.

### 11.2 First implementation: decoded-content hash

Hash decoded tile palette indices plus bit depth. Keep palette, source type, BG number, and other context separate.

Example profile matching cascade:

```text
tileHash = A1B2...                         -> generic stone
tileHash = A1B2... + source = BG          -> stone background
tileHash = A1B2... + bg = BG2             -> wall face
tileHash = A1B2... + bg = BG1             -> floor decoration
tileHash = A1B2... + palette = 5          -> wet/blue variant
tileHash = A1B2... + room = EasternPalace -> explicit override
```

Rules should be deterministic and ordered by specificity. When two rules tie, report an authoring error rather than depending on file order silently.

### 11.3 Asset groups

Animated assets need grouping:

```text
Torch
  - hash(frame_0)
  - hash(frame_1)
  - hash(frame_2)
  - hash(frame_3)
```

All frames inherit shared material, light, anchors, and geometry defaults. Individual frames may override masks.

Characters require higher-level grouping. A sprite identity may be derived from:

- OAM dimensions.
- Palette.
- Ordered or unordered constituent tile hashes.
- Relative tile layout.
- Optional game adapter hints.

Do not attempt perfect character-state recognition in the first milestone. Tag Link manually if necessary, or light all matching constituent pieces with a shared character material.

### 11.4 Palette policy

Do not hash final RGB colors as the default identity. The same art under red and blue palettes may be the same asset with different appearance or light semantics. Preserve:

- Base decoded-content identity.
- Palette index.
- Current palette colors if a rule needs color-sensitive behavior.

### 11.5 VRAM provenance — later

If hashing becomes ambiguous, instrument DMA and VRAM writes to track where current bytes originated:

```text
ROM/source address
    -> DMA/decompression event
    -> VRAM range/version
    -> tile cache entry
    -> draw instance
```

Potential benefits:

- Stable identity across palette changes.
- Separation of identical-looking but semantically distinct assets.
- Better animation grouping.
- Authoring links to extracted ROM assets.

Risks:

- Graphics may be generated or transformed in RAM.
- Compression and staging buffers make provenance nontrivial.
- Source addresses can be game/revision-specific.
- It adds invasive emulator instrumentation.

Implement provenance only after captures demonstrate a concrete identity failure that context rules cannot solve.

---

## 12. Profile and authoring data

### 12.1 Requirements

The profile format should be:

- Human-readable during early development.
- Versioned.
- Deterministic.
- Able to express defaults, groups, variants, and context-specific overrides.
- Referenced by ROM identity/revision.
- Independent of Metal.
- Able to reference small auxiliary textures.
- Strictly validated with useful diagnostics.

JSON, YAML, or TOML can all work. YAML is convenient for authoring but must be parsed strictly. JSON is less pleasant by hand but has simpler interoperability. Choose one after checking existing Snes9x dependencies; do not add a large dependency solely for the prototype.

### 12.2 Example profile

```yaml
schema_version: 1

game:
  title: "The Legend of Zelda: A Link to the Past"
  region: "USA"
  rom_sha256: "<user-owned-rom-hash>"

materials:
  dungeon_floor:
    surface_class: floor
    roughness: 0.82
    metalness: 0.0
    specular_level: 0.25
    z_min: 0.0
    z_max: 0.0
    receives_gi: true
    casts_shadow: false

  dungeon_wall:
    surface_class: wall_face
    roughness: 0.88
    metalness: 0.0
    z_min: 0.0
    z_max: 2.0
    receives_gi: true
    casts_shadow: true
    normal_map: textures/dungeon_wall_normal.png
    occlusion_map: textures/dungeon_wall_occlusion.png

asset_groups:
  dungeon_torch:
    tile_hashes:
      - "v1:4bpp:0123456789abcdef"
      - "v1:4bpp:1111111111111111"
      - "v1:4bpp:2222222222222222"
    material: torch_fixture
    emission_map: textures/torch_emission.png
    light:
      type: point
      anchor: [4.0, 3.0]
      height: 1.35
      radius: 96.0
      intensity: 8.0
      color_linear: [1.0, 0.28, 0.06]
      flicker:
        mode: deterministic_noise
        amount: 0.06
        frequency_hz: 7.0

rules:
  - match:
      tile_hash: "v1:4bpp:aaaaaaaaaaaaaaaa"
      source: background
      bg: 1
    material: dungeon_floor

  - match:
      tile_hash: "v1:4bpp:aaaaaaaaaaaaaaaa"
      source: background
      bg: 2
    material: dungeon_wall
```

The profile should never include copyrighted image data extracted from a ROM unless distribution rights are clear. User-authored normal/height/emission masks are safer when they do not reconstruct original art.

### 12.3 Capture-backed authoring workflow

The long-term workflow should resemble:

```text
Run game
  -> pause/capture frame
  -> inspect hovered pixel
  -> identify tile/sprite/group
  -> show all occurrences and animation variants
  -> assign material/geometry/light
  -> paint small auxiliary masks
  -> hot reload
  -> save profile
```

Do not build a polished standalone suite first. The first human-usable
workbench should consume the platform-neutral captures introduced in Phase 3,
so profile authoring does not require a running emulator and does not become
coupled to Metal or macOS presentation code. Begin with:

- A captured-screen view with hover and click selection.
- Pixel inspection that identifies the winning tile, source layer, palette,
  asset group, rule, and material.
- Highlighting every occurrence of the selected identity in the frame.
- Navigation among animation variants in an asset group.
- Forms for material, surface class, geometry interval, and light metadata.
- A zoomed nearest-neighbor 8x8 editor with isolatable layers for per-pixel
  material selection, occlusion, height, normal, and emission data. Material
  boundaries may occur inside one tile, and sparse occluders such as bars must
  block only their authored pixels. Every layer exposes explicit numeric or
  categorical values rather than color-only meaning.
- Profile and auxiliary-file writes through the same parser and validator used
  by the runtime.
- Immediate replay/debug-view refresh after edits, followed by live hot reload
  when needed.

The workbench may initially be an in-process debug window or a small local
application. Its storage output must remain the canonical, reviewable profile
and auxiliary files; no opaque editor database may become required. Extracted
ROM imagery may be displayed from a user's local capture but must not be
silently copied into distributable profile assets.

---

## 13. Material model

### 13.1 Keep the default model simple

The renderer can support physically inspired parameters without requiring physically perfect assets. Suggested minimum:

```text
surface class
base/reference color policy
normal
zMin/zMax or height
roughness
specular level
metalness
opacity
transmission
emission
occlusion/castsShadow
receivesLight/receivesGI
lighting layer
```

### 13.2 Original art is not pure albedo

SNES art usually contains painted highlights and shadows. Treating it as physical albedo can double-light the image:

```text
painted lighting in original art
    x
new physical lighting
```

The project must explicitly compare two modes:

1. **Enhanced-original mode:** Treat original color as base color and apply restrained lighting. This is the recommended first mode.
2. **Relit-art mode:** Use authored or inferred “delit” albedo and allow stronger directional lighting. This is a later art pipeline.

A possible middle ground is palette-ramp normalization: identify ramps of dark/mid/light colors and reduce encoded luminance while preserving hue and texture. This is research work, not a prerequisite.

### 13.3 BRDF recommendation

Use a pragmatic direct-light model:

- Lambert or Burley diffuse.
- GGX specular if normals and roughness are present.
- Schlick Fresnel.
- Non-metallic defaults.
- Energy-conserving clamps.

Keep indirect GI primarily diffuse. Full path-traced glossy reflections are unnecessary to prove the visual concept.

### 13.4 Transparency and dithering

SNES graphical transparency and physical transmission are different. A sprite’s transparent background means “no surface,” while water or glass may transmit light. Dithered faux-transparency should not become hundreds of tiny optical holes by default.

Use authored semantics:

```text
coverage/visibility mask
opacity
transmission
shadow transmission
```

Defer refraction and wavelength-dependent effects.

---

## 14. Light semantics

The game usually does not expose “this is a torch” in a generic renderer-readable way. Light sources must be attached to recognized assets, effects, or game-specific events.

### 14.1 Asset-driven lights

Examples:

**ALTTP**

- Torches.
- Lantern/fire effects.
- Fireballs.
- Explosions.
- Fairies and magic.
- Lightning.
- Windows or openings.

**Super Metroid**

- Power beam and projectiles.
- Missiles.
- Explosions.
- Lava and heated surfaces.
- Door glows.
- Save stations.
- Environmental electrical effects.

When a recognized asset is drawn, instantiate a light at the object’s position using authored anchors and height.

### 14.2 Deterministic animation

Flicker must be deterministic per emulated frame or source instance. Avoid wall-clock randomness because:

- Save-state replays should reproduce images.
- Capture comparisons need stable output.
- Frame pacing should not alter the light pattern.

Seed procedural flicker from stable profile/light IDs plus emulated frame number.

### 14.3 Emission versus lights

An emissive mask controls visible self-emission. A light controls radiance injected into the scene. They often occur together but are separate:

- Small flame: emissive pixels + point/area light.
- Glowing UI: emissive only, no world light.
- Hidden gameplay light: light only, if desired.

### 14.4 Anchors and flips

Light anchors are local to an asset or sprite group. H/V flips must transform anchors. For assembled sprites, define whether the anchor is relative to the OAM object bounds or a constituent tile.

---

## 15. 2D versus 2.5D lighting

### 15.1 Why pure 2D is useful

Pure 2D occlusion is easy to prototype and can produce compelling soft shadows and bounce light. At SNES resolution, even expensive per-pixel techniques are plausible.

Use a pure 2D mode to validate:

- Identity and material buffers.
- Emissive sources.
- Distance fields.
- Direct shadows.
- GI stability.
- The visual compatibility of modern light with pixel art.

### 15.2 Why pure 2D eventually fails

Top-down/oblique SNES art implies height. A floor pixel and a wall pixel occupy the same 2D image plane but represent different physical geometry. Treating every wall pixel as an infinitely tall blocker can produce incorrect shadows.

PPU priority cannot solve this because priority is a drawing order, not physical depth.

### 15.3 Proposed 2.5D model

Represent surfaces and blockers with:

```text
(x, y)
zMin
zMax
surface normal
coverage/occlusion mask
```

Represent lights with:

```text
(x, y, z)
radius
intensity
color
```

Example conventions:

```text
floor              z = 0
short barrier      z = [0, 0.7]
full wall face     z = [0, 2.0]
wall top           z = 2.0
tree canopy        z = [2.0, 3.0]
Link               z = [0, 1.4]
wall torch light   z = 1.3
```

A shadow query can traverse the 2D field while comparing the ray’s interpolated Z against blocker intervals. This keeps acceleration two-dimensional while avoiding many obvious height errors.

### 15.4 Recommended sequencing

1. Binary 2D occlusion.
2. Per-material blocker height.
3. Per-tile height masks.
4. Sloped or layered surfaces only if needed.

Do not begin with arbitrary meshes or a full 3D reconstruction.

---

## 16. GI and shadow techniques

### 16.1 Evaluation criteria

The best algorithm is not necessarily the most physically accurate. Evaluate:

- Single-frame stability.
- Behavior under abrupt sprite motion and camera scrolling.
- Soft-shadow quality.
- Emissive area support.
- Bounce-light quality.
- Compatibility with height-aware occlusion.
- Ease of debugging.
- Metal implementation complexity.
- Performance on Apple Silicon and Intel Macs if both matter.

### 16.2 Candidate A — SDF/JFA ray marching

Build a binary/height-aware occlusion field, generate a distance field with jump flooding, and ray march visibility/radiance.

Pros:

- Conceptually straightforward.
- Good soft-shadow prototypes.
- Fits native or 2× SNES resolution.
- Related to the 2D GI experiments that motivated the project.

Cons:

- Thin features and mask discretization need care.
- Dynamic updates may require rebuilding the field.
- Height intervals complicate a scalar SDF.
- Multi-bounce quality may require many directions/samples.

### 16.3 Candidate B — Radiance Cascades

Radiance Cascades are especially interesting for real-time 2D GI because they distribute spatial and angular resolution across distance ranges and can produce a stable result each frame.

Pros:

- Strong fit for low-resolution 2D scenes.
- Potentially avoids temporal accumulation.
- Supports emissive fields and diffuse transport.
- Large GPU budget relative to SNES resolution.

Cons:

- More implementation complexity.
- Multiple formulations and edge cases.
- Extending to height-aware transport requires design work.
- Validation and debugging tools are essential.

### 16.4 Candidate C — Brute-force rays/path tracing

At 256×224, brute-force sampling is more plausible than it sounds.

Pros:

- Flexible reference implementation.
- Useful as an offline or slow “ground truth” capture.
- Easy to extend conceptually.

Cons:

- Stochastic noise is visually harsh on pixel art.
- Temporal accumulation introduces ghosting and reprojection problems.
- Moving sprites and camera scrolling expose instability immediately.

### 16.5 Recommendation

Implement in this order:

1. Analytic point lights with hard shadows against a binary occluder field.
2. Soft shadows using a deterministic SDF/ray-march method.
3. A low-complexity diffuse bounce prototype.
4. Radiance Cascades as the leading production GI candidate.
5. A slow brute-force reference path for selected captured frames, not necessarily real-time gameplay.

Avoid temporal accumulation until a single-frame method has been exhausted. Pixel art makes crawling noise, ghosting, and unstable penumbras unusually obvious.

---

## 17. Color pipeline

Do all new lighting in linear HDR.

```text
Snes9x RGB555/reference color
    -> decode to normalized RGB
    -> convert to defined linear working space
    -> apply direct lighting, shadows, emission, GI, BRDF
    -> optional bloom
    -> tonemap/exposure
    -> display transform
    -> nearest-neighbor presentation or selected scaling
```

Do not multiply lighting directly into display-encoded colors.

The exact interpretation of SNES color as a modern display color is partly artistic. Start with a documented sRGB-like decode and allow later calibration. Ensure the original/unlit presentation path remains bitwise or visually faithful.

---

## 18. macOS and Metal path

### 18.1 Existing frontend

The Snes9x macOS frontend already uses Metal to present the completed frame. The current shader is essentially a fullscreen texture sample with nearest/linear filtering options. This means Metal device, drawable, pipeline, and presentation integration already exist.

The current conceptual path is:

```text
software PPU
    -> 16-bit framebuffer
    -> frontend conversion/upload
    -> Metal texture
    -> fullscreen quad
```

The proposed path is:

```text
software PPU
    +-> original color texture
    +-> visible ID/layer textures
    +-> material/instance buffers
    +-> light buffer
    +-> occluder/height textures
          |
          v
      Metal compute passes
          |
          +-> distance/visibility representation
          +-> direct illumination
          +-> indirect illumination
          +-> composite HDR target
          |
          v
      tonemap and present
```

### 18.2 GPU resource strategy

For the prototype:

- Use small dedicated textures for IDs and fields.
- Use storage buffers for instances/materials/lights.
- Use double- or triple-buffered uploads to avoid CPU/GPU hazards.
- Keep a native-resolution compute domain at first.
- Capture Metal frames frequently.

Later optimize by:

- Packing channels.
- Uploading only changed material/profile tables.
- Reusing persistent textures.
- Using shared or managed memory appropriately for the target Mac.
- Separating static room occluders from dynamic sprite occluders.

### 18.3 API boundary

The Metal layer should receive an immutable platform-neutral frame packet. It should not reach into `PPU`, `IPPU`, or `GFX` directly. This preserves:

- Testability.
- Replay from captures without emulation.
- Future Vulkan/D3D backends.
- A clean division between extraction bugs and lighting bugs.

### 18.4 Offline replay tool

As early as possible, create a capture format containing:

- Original color frame.
- Visible metadata buffers.
- Tile/sprite instances.
- Material/profile revision.
- Lights.
- Viewport/domain dimensions.

Then allow the Metal renderer to load and replay a capture without running the emulator. This will dramatically shorten shader iteration and make deterministic tests possible.

---

## 19. Debugging and validation tooling

Debuggability is a core feature. The project combines emulator rendering, asset recognition, authored semantics, and GPU lighting; without strong inspection tools, errors will be misdiagnosed across layers.

### 19.1 Required debug views

- Original Snes9x output.
- Final enhanced output.
- Side-by-side and difference views.
- Surface ID false-color view.
- Instance ID false-color view.
- BG/OBJ source classification.
- PPU priority/depth view.
- Material ID view.
- Surface class view.
- Normals.
- Height/Z.
- Occlusion mask.
- Distance field.
- Emission.
- Direct light only.
- Shadow visibility only.
- Indirect light only.
- UI bypass mask.
- Unknown/unmatched assets highlighted.

### 19.2 Pixel inspector

Clicking or hovering a pixel should report:

```text
screen coordinates
original RGB555/RGB value
surface/instance/material IDs
source type and BG/OBJ index
tile hash and palette
tile number/VRAM address
OAM index if applicable
PPU priority and flags
matched profile rule
zMin/zMax and normal
light contribution summary
```

### 19.3 Capture and golden tests

Keep representative deterministic captures for:

- Static dungeon room.
- Scrolling room.
- Animated torch.
- Link walking behind/in front of priority elements.
- Menus/HUD.
- Palette animation.
- Main/sub-screen color math.
- Mosaic/hi-res/special effects as they are added.

Tests should include:

- With remaster disabled, original framebuffer matches the upstream/reference result.
- Instrumentation does not alter emulation state or timing.
- Stable tile content produces stable hashes.
- H/V flips preserve identity and transform auxiliary data correctly.
- Save-state replay produces deterministic metadata and lighting.
- Profile rule resolution is deterministic.
- Unknown assets use safe defaults.
- Unsupported rendering paths cannot leave stale metadata.

### 19.4 Performance metrics

Track separately:

- Emulator frame time.
- Instrumentation CPU time.
- Tile hashing/cache misses.
- Frame packet build time.
- CPU-to-GPU upload time.
- Per-compute-pass GPU time.
- Composite/present time.
- Buffer sizes and peak allocations.

Do not optimize before basic measurements exist. The native scene resolution gives substantial budget, but per-pixel CPU metadata writes and excessive frame allocations can still become avoidable bottlenecks.

---

## 20. Phased implementation roadmap

### Phase 0 — Establish the fork and baselines

Deliverables:

- Build and run upstream Snes9x on macOS.
- Record the exact upstream commit.
- Create a minimal fork branch for remaster work.
- Select a legally obtained, supported ROM revision for local testing.
- Capture reference screenshots/save states for one ALTTP dungeon room.
- Document how to reach the test scene reproducibly.
- Add no lighting changes yet.

Exit criteria:

- The same save state reaches the same reference frame repeatedly.
- The current macOS output path is understood from core framebuffer to Metal presentation.

### Phase 1 — Trace and instrument one frame

Deliverables:

- Trace one frame through `RenderScreen`, `DrawBackground`, `DrawOBJS`, tile conversion, and normal tile rasterization.
- Add feature-flagged frame begin/end hooks.
- Add `RemasterDrawContext` for common BG and OBJ paths.
- Write visible `SurfaceId` only on winning pixels.
- Render a false-color surface-ID debug view.
- Mark unsupported paths visibly.

Exit criteria:

- The false-color ID image aligns with the original image under sprites, priority, and clipping in the chosen room.
- Disabling the remaster feature preserves reference output.

### Phase 2 — Tile identity and profile matching

Deliverables:

- Hash decoded 2/4/8-bit tile cache content.
- Dump observed hashes and example tile images/indices.
- Implement a versioned profile parser.
- Implement specificity-based rule matching.
- Support asset groups for animated tile frames.
- Author floor/wall/door/torch/Link/prop entries for one room.

Exit criteria:

- The same scene resolves consistently after save/load and camera movement.
- Unknown tiles are easy to identify.
- Ambiguous matches produce diagnostics.

### Phase 3 — Platform-neutral frame packet and capture replay

Deliverables:

- Produce `RemasterFrame` with visible IDs, instances, materials, and lights.
- Serialize deterministic captures.
- Add an offline frame replay path for renderer development.
- Add pixel inspection and core debug views.
- Preserve the decoded tile indices, contexts, group variants, and occurrence
  links needed by an authoring client.

Exit criteria:

- A captured frame can be rendered without running the emulator.
- Capture output is deterministic for the same save-state replay.
- A tool can map a selected captured-screen pixel back to its asset identity,
  matching rule, instance, and all visible occurrences.

### Phase 4 — Human-usable authoring workbench

Deliverables:

- Open a Phase 3 capture and display the original frame with selectable tiles
  and sprites.
- Inspect the selected pixel's identity, source context, profile rule, group,
  material, geometry, and auxiliary maps.
- Highlight all visible occurrences and browse animation-group variants.
- Create and edit material assignments, including per-pixel selectors among
  named materials, surface classes, `zMin`/`zMax`, and shadow/GI flags without
  hand-editing TOML.
- Paint independent 8x8 occlusion, height, normal, and emission values, including
  sparse one-pixel blockers, with explicit inspection modes for each channel.
- Save canonical profile and auxiliary files atomically, report validation
  errors at the edited field, and refresh replay/debug views after edits.

Exit criteria:

- A human can start from an unknown tile on a captured screen, classify it,
  assign physical height/material properties, paint its occlusion pixels, save
  the result, and reopen it without editing source text.
- Every edit has a numeric or categorical inspection mode; metadata is never
  understandable only by looking at false colors.
- Edits apply consistently to all intended occurrences and animation variants,
  with an explicit choice between group defaults and per-frame overrides.
- The saved output loads through the runtime profile validator and produces the
  same result in offline replay and live emulation.

### Phase 5 — Metal direct lighting

Deliverables:

- Upload reference color and metadata textures.
- Add linear HDR working target.
- Render authored normals/heights/materials.
- Add one deterministic point light attached to the torch.
- Add hard shadows from authored occluders.
- Composite UI last.
- Add exposure and comparison controls.

Exit criteria:

- The torch illuminates nearby surfaces and follows the real game object.
- Walls block light according to authored semantics.
- Link receives light without corrupting sprite visibility.
- The original frame is available instantly for comparison.

### Phase 6 — Soft shadows and 2D GI

Deliverables:

- Build a dynamic occlusion texture.
- Implement a distance-field or equivalent visibility representation.
- Add deterministic soft shadows.
- Add emissive area contribution.
- Implement a first diffuse-bounce technique.
- Compare native and 2× lighting resolutions.

Exit criteria:

- Stable output during camera movement and animation.
- No required temporal accumulation.
- Performance leaves headroom on the target Mac.

### Phase 7 — Height-aware 2.5D transport

Deliverables:

- Add per-material `zMin`/`zMax`.
- Add light height.
- Make shadow tests height aware.
- Add per-tile height maps where constant intervals are insufficient.
- Compare pure-2D and 2.5D captures.

Exit criteria:

- Wall/floor/ledge relationships produce visibly more plausible shadows.
- Height metadata remains authorable and debuggable.

### Phase 8 — Radiance Cascades evaluation

Deliverables:

- Implement a Metal Radiance Cascades prototype against captured frames.
- Compare quality, stability, and timing with SDF/ray-march GI.
- Test dynamic lights and occluders.
- Decide the primary production GI path.

Exit criteria:

- A documented algorithm choice based on target-hardware measurements and visual captures.

### Phase 9 — Broader scene and game coverage

Deliverables:

- Additional ALTTP rooms, outdoors, caves, and effects.
- Super Metroid proof scene.
- Better sprite grouping.
- Main/sub-screen metadata where required.
- Game-adapter interface for semantic hints.
- Extend the authoring workbench for room-scale and second-game workflows.

Exit criteria:

- The architecture survives a second game without embedding ALTTP assumptions into the generic extraction layer.

---

## 21. Recommended first implementation slice

Keep the first slice small enough to finish and inspect.

### Scene

One ALTTP dungeon room containing:

- A mostly static floor.
- Several wall tiles.
- A door or opening.
- One torch.
- Link.
- One pot or similar prop.
- A stable HUD.

### Assets to tag

Approximately:

```text
5 floor tile variants
8 wall/edge tile variants
1 door group
1 animated torch group
Link, initially coarse
1 prop
HUD exclusion rule
```

### Visual milestone

The first compelling result is not full GI. It is:

- Original room remains pixel correct.
- A torch emits warm light.
- Nearby floor and walls receive authored normal-based shading.
- Walls cast deterministic shadows.
- Link moves through the light correctly.
- HUD remains unaffected.
- A hotkey toggles original/enhanced rendering.

This milestone validates the complete information path from PPU draw to authored identity to Metal light.

---

## 22. Risks and mitigations

### Risk: Instrumentation misses renderer variants

**Symptoms:** stale IDs, lighting leaks, incorrect metadata under mosaic/hires/clipping/color math.  
**Mitigation:** catalog every tile renderer path; initialize buffers to an obvious “unknown” sentinel; add debug overlays for unsupported pixels; target a constrained common path first.

### Risk: Per-pixel CPU overhead is too high

**Symptoms:** emulator slowdown despite cheap GPU passes.  
**Mitigation:** write compact IDs only; avoid material lookup and allocation in pixel loops; use tables; measure; compile hooks out or branch once when disabled.

### Risk: Content hashes are semantically ambiguous

**Symptoms:** one tile receives floor metadata in one location and wall metadata in another.  
**Mitigation:** contextual rules by source/BG/palette/region; asset groups; game adapter hints; VRAM provenance later.

### Risk: Animated or assembled sprites are hard to identify

**Symptoms:** characters flicker between materials or lights jump.  
**Mitigation:** group hashes; recognize OAM-level compositions; attach lights to object anchors; add adapter hints for important entities.

### Risk: Original painted shading clashes with new lighting

**Symptoms:** overly dark shadows, doubled highlights, muddy color.  
**Mitigation:** start with restrained light modulation; preserve ambient fill; test palette-ramp normalization later; allow per-material response strength.

### Risk: PPU priority is mistaken for physical depth

**Symptoms:** impossible shadows and incorrect object heights.  
**Mitigation:** keep PPU priority and physical `zMin/zMax` separate in both data and debug views.

### Risk: Screen-space domain causes edge popping

**Symptoms:** light/shadows appear only when sources enter the viewport.  
**Mitigation:** padded domain; inspect offscreen tilemap/OAM data; move to room-level domains for supported games.

### Risk: Temporal GI damages pixel-art stability

**Symptoms:** crawling noise, ghost trails, unstable penumbras.  
**Mitigation:** prioritize deterministic single-frame methods; use brute-force temporal methods only as references until motion/reprojection data exists.

### Risk: Authoring workload dominates rendering work

**Symptoms:** every new room requires excessive manual configuration.  
**Mitigation:** build the focused capture-backed authoring workbench before
direct lighting; defer only the polished standalone suite and broad workflow
automation until repeated use exposes concrete needs.

### Risk: Core and platform code become tightly coupled

**Symptoms:** Metal types leak into PPU files; captures cannot replay; other ports break.  
**Mitigation:** immutable platform-neutral `RemasterFrame`; minimal hook API; Metal consumes but does not query emulator internals.

### Risk: Upstream merges become painful

**Symptoms:** repeated conflicts in renderer hot paths.  
**Mitigation:** minimize edits to existing files; centralize calls; avoid broad formatting changes; record upstream base; keep remaster files separate.

### Risk: Legal/distribution assumptions are wrong

**Symptoms:** inability to share binaries, profiles, or assets.  
**Mitigation:** preserve Snes9x license notices; remain non-commercial unless permissions change; require user-owned ROMs; do not distribute ROM-derived assets; obtain legal review before public release.

---

## 23. Deferred work

Defer these until the first room demonstrates value:

- Full GPU PPU replacement.
- Generalized native/static-recompiled game runtime.
- Widescreen scene reconstruction.
- High-resolution replacement art.
- 120 Hz or interpolated animation.
- Mode 7 enhancement.
- Perfect DMA/ROM provenance.
- Automated material inference.
- Machine-learning asset classification.
- Full physically based transparency/refraction.
- Glossy multi-bounce GI.
- Global room reconstruction for arbitrary games.
- A polished standalone authoring suite.
- Networked sharing/marketplace for enhancement packs.
- Cross-platform render backends.

These may become valuable, but none is required to answer the first visual and architectural questions.

---

## 24. Concrete next steps for the coding agent

1. **Inspect repository state and instructions.** Record the current Snes9x commit, build layout, local changes, and applicable `AGENTS.md` files.
2. **Build before modifying.** Run the unmodified macOS target and confirm a test ROM can reach the selected save-state scene.
3. **Map the exact frame path.** Trace the selected revision from `S9xUpdateScreen()`/`RenderScreen()` through `DrawBackground()`, `DrawOBJS()`, tile conversion/cache, and all normal 1× winning-pixel functions.
4. **Write a short implementation note.** List every renderer function that can write a visible pixel in the selected mode and which context is available at each call site.
5. **Add a disabled remaster module.** Create frame/context types and no-op hooks without changing output.
6. **Add deterministic frame lifecycle.** Clear buffers to sentinel values and finalize an immutable frame packet.
7. **Instrument backgrounds first.** Populate draw context and write `SurfaceId` on winning pixels.
8. **Add a false-color debug view.** Confirm exact alignment through scroll, priority, and clipping.
9. **Instrument objects.** Preserve OAM-level grouping plus constituent tile identities.
10. **Hash decoded tile cache content.** Version the hash; log cache misses and observed identities.
11. **Create a minimal profile.** Hard-code or parse only enough to tag the chosen floor/wall/torch assets; do not over-design the schema.
12. **Export a deterministic capture.** Make renderer and authoring work possible without rerunning emulation.
13. **Build the focused authoring workbench.** Select captured pixels, inspect occurrences and variants, edit materials/heights/masks, validate, and save canonical profile data.
14. **Extend the Metal presentation path.** Upload IDs/materials and render a no-op composite first.
15. **Add one authored point light.** Use linear HDR and a simple attenuation curve.
16. **Add binary occlusion shadows.** Confirm wall and floor semantics before building GI.
17. **Review milestone results with captures.** Decide whether the aesthetic warrants the next phase and which GI algorithm to prioritize.

The coding agent should resist expanding scope until the surface-ID overlay is correct. If semantic identity does not align with the original frame, every later lighting artifact becomes harder to diagnose.

---

## 25. Questions to answer during implementation

### Core renderer

- Which tile rasterizer variants does ordinary ALTTP gameplay actually hit?
- Can one lightweight hook cover normal, clipped, and mosaic paths cleanly?
- When does main/sub-screen composition make a single visible surface ID insufficient?
- What buffer dimensions and offsets are active in normal and double-width modes?
- Are any rendering functions multi-threaded or re-entrant in the target build?

### Identity

- How stable are decoded tile hashes across room transitions and save-state replay?
- Does palette ID provide enough context for the first room?
- How often does identical art have conflicting semantics?
- Can an OAM object be grouped reliably across animation frames?

### Geometry

- Is tile-constant `zMin/zMax` enough for ALTTP dungeon walls?
- Which surfaces need per-pixel height masks?
- Should characters cast full-height billboard shadows or simplified occupancy shadows?
- How should elevated BG layers receive and cast light?

### Lighting

- Does direct lighting over original painted shading look good at conservative intensity?
- Is native-resolution light sufficient, or is 2× visibly better?
- How much ambient preservation is needed to retain the original art direction?
- Do deterministic SDF shadows remain stable while scrolling?
- Does Radiance Cascades materially improve bounce lighting over a simpler method?

### Authoring

- What information does an artist repeatedly need to inspect?
- Which profile rules are difficult to express textually?
- How should animated groups and flipped anchors be previewed?
- What game-specific semantic adapter is justified without contaminating the generic core?

---

## 26. Suggested success metrics

### Prototype success

- Remaster-disabled output matches the baseline.
- Surface IDs align with the selected room’s visible pixels.
- The chosen assets resolve reliably after save/load and animation.
- The torch light follows the game object with no manual position scripting.
- Walls block light and floors receive it correctly.
- HUD bypass works.
- Enhanced rendering maintains target frame rate on Nic’s Mac.
- The final image is judged visually compelling enough to continue.

### Architecture success

- Core extraction code has no Metal dependency.
- Captures replay without the emulator.
- Unsupported pixels/scenes fail visibly and fall back safely.
- A second room can be authored without changing generic renderer code.
- A small Super Metroid test does not require redesigning the frame packet.

---

## 27. Source and reference links

### Primary implementation references

- [Snes9x repository](https://github.com/snes9xgit/snes9x)
- [Snes9x `gfx.cpp`](https://github.com/snes9xgit/snes9x/blob/master/gfx.cpp)
- [Snes9x `tile.cpp`](https://github.com/snes9xgit/snes9x/blob/master/tile.cpp)
- [Snes9x `tileimpl-n1x1.cpp`](https://github.com/snes9xgit/snes9x/blob/master/tileimpl-n1x1.cpp)
- [Snes9x macOS Metal renderer](https://github.com/snes9xgit/snes9x/blob/master/macosx/mac-render.mm)
- [Snes9x Metal shaders](https://github.com/snes9xgit/snes9x/blob/master/macosx/shaders.metal)
- [Snes9x license](https://github.com/snes9xgit/snes9x/blob/master/LICENSE)

### Related projects

- [PixelRamp SNES Remaster Toolkit](https://github.com/Artificial-Age/PixelRamp-SNES-Remaster-Toolkit)
- [Super ZSNES](https://www.zsnes.com/)
- [`snesrev/zelda3`](https://github.com/snesrev/zelda3)
- [`snesrev/sm`](https://github.com/snesrev/sm)

### Lighting research that motivated the project

- [Samuel Bigos — 2D Global Illumination in Godot](https://samuelbigos.github.io/posts/2dgi1-2d-global-illumination-in-godot.html)
- [Samuel Bigos tutorial projects](https://github.com/samuelbigos/tutorial_projects)
- [Unity 2D GI discussion referenced in the original conversation](https://www.reddit.com/r/GraphicsProgramming/comments/1opal0p/working_on_2d_global_illumination_specifically/)

Treat performance claims and implementation details from third-party demonstrations as inspiration until reproduced on the target Mac and in this architecture.

---

## 28. Suggested kickoff prompt for OpenCode

```text
Read AIDocs/00-index.md first, then read the relevant project documents before
changing code. For architecture or roadmap work, read
AIDocs/core/01-architecture-and-roadmap.md.

Then inspect this Snes9x fork and report:

1. The exact upstream commit and local worktree state.
2. Applicable AGENTS.md instructions.
3. How the macOS target builds and presents GFX.Screen through Metal.
4. The exact call path for one normal-resolution frame through RenderScreen,
   DrawBackground, DrawOBJS, tile conversion/cache, and the winning-pixel
   depth test.
5. Every renderer variant that must eventually receive metadata hooks.
6. A minimal Phase 1 patch plan that keeps stock rendering authoritative,
   adds no Metal dependency to the emulator core, and can be disabled with
   negligible overhead.

Do not implement GI yet. Begin with deterministic frame lifecycle,
RemasterDrawContext, a compact visible SurfaceId buffer, and a false-color
debug visualization. Preserve upstream behavior and keep edits isolated.
```

---

## 29. Final recommendation

Proceed with the Snes9x fork now. Do not wait for Super ZSNES access or PixelRamp source. Both projects validate the direction, but neither is currently a dependable implementation dependency.

The highest-leverage first task is not a lighting shader. It is a correct, inspectable semantic bridge from Snes9x’s existing PPU draw decisions to a platform-neutral `RemasterFrame`. Once that bridge exists, direct lighting, GI algorithms, material experiments, and authoring tools can evolve independently without sacrificing emulator correctness.

Keep the first content target deliberately small, preserve the original framebuffer at every stage, and make every inferred or authored semantic visible in debug views. That is the shortest credible route from the concept to an image that can answer whether this project is artistically worth pursuing.
