# Native Metal 4 and MetalFX renderer

Erik's requested end state is a private, full-fidelity Apple silicon XCOM 2/WotC port, including installed Workshop mods. Modernisation covers the entire graphics path, not only a post-processing scaler. The original installation remains untouched.

## Verified local evidence (27 December 2026)

- macOS 27.4; Xcode 27.1 with macOS 27 SDK; Apple M4 Pro, unified memory. Metal 4, MetalFX spatial and temporal scaling, interpolation (including their Metal 4 implementations) and hardware ray tracing reported supported by the actual device.
- Original Feral WotC executable is x86_64. The static inventory recognises public API names for queues, render/compute pipelines, resources and uploads, draws and dispatch, and GL/D3D interoperability. It links Metal and OpenGL weakly; no MetalFX or recognisable Metal 4 public selectors were found. Imports and strings alone cannot establish the live render backend.
- The ARM64 original offscreen test creates a Metal 4 compiler, queue, reusable command allocator, command buffer and explicit resident texture allocations. It executes a real Metal 4 MetalFX spatial scale 320×180 → 640×360, synchronises with a shared event, reads back all 230,400 pixels and compares their RGBA values. Zero mismatches within ±3. A Metal 4 temporal scaler with colour/depth/motion formats and dynamic resolution support also successfully allocates. No proprietary game assets are used.
- Actual temporal history, motion vector correctness, scene rendering, frame interpolation, performance gain and game integration remain unverified. The game still runs under Rosetta.

Reproduce:
```sh
xcrun clang -O2 -fobjc-arc -arch arm64 -mmacosx-version-min=26.0 \
  -framework Foundation -framework Metal -framework MetalFX \
  tests/metal4_probe.m -o build/metal4_probe
build/metal4_probe
python3 tools/graphics_inventory.py "/path/to/installed/XCOM 2 WotC"
```

## Conversion architecture and coverage

| Legacy graphics contract | Target native backend | Fidelity/performance gate |
|---|---|---|
| Device/context/swap chain | Metal 4 command queues, CAMetalLayer, explicit drawable scheduling | No main-thread GPU fence waits; correct resize, fullscreen, vsync and HDR policy |
| Pipeline state and shader permutations | MSL, Metal 4 compiler, persistent pipeline cache keyed by actual shader/material content, options and driver/SDK identity | Golden images across materials, lighting, shadow, decals, geometry, particles; no missing mod shaders |
| Vertex/index/constant bindings | Metal 4 argument tables, reusable command allocators and resource lifetime tracking | No per-draw avoidable allocs, stale resource references or missed bindings |
| Textures, uploads, mipmaps | Asynchronous staging on unified memory, appropriate compressed textures, mip streaming, explicit residency sets and reuse | Same texture/mip selection and mod override precedence; bounded memory/eviction; no blocking upload on render thread |
| Geometry, draw calls, instancing | Native Metal render/compute encoders, batch safe identical material/mesh work, indirect draws where profiling proves a benefit | Preserve transparency ordering, culling, skinned/skeletal animation and terrain visibility |
| Deferred lighting, shadows, AO, fog, post-process | Render graph, tile-friendly attachments and GPU profiling; preserve original effects and reference checks | No visual regression or indiscriminate quality reduction |
| Motion/depth/HDR | Real previous/current camera and object transforms, jitter, depth convention and exposure, reactive transparency | Temporal scaler receives valid per-pixel motion, depth and exposure; reset at scene/camera cuts, resize, teleport |
| HUD/tactical UI/video | Composite native-resolution text, targeting outlines, markers, cursor and UI after reconstruction; preserve movie and UI layer colour | No smeared UI, stale labels or generated input feedback |
| Present/display | Real rendered frames first; optional interpolated frames using MetalFX with correct presentation spacing | Report genuine simulation/render FPS separately from generated display FPS; disable interpolation at low/irregular base FPS or excessive latency |

## Quality tiers and budget (3440×1440 output)

Native 3440×1440 (reference) and quality mode 2580×1080 (56.25% of native scene pixel count); balanced 2296×960 (~44.5%); performance 1720×720 (25%). These are internal scene pixel counts, not guaranteed frame-rate multipliers. Preserve UI at 3440×1440. Start temporal reconstruction in quality mode; dynamic resolution controlled by measured GPU time and rate-limited transitions, not arbitrary resolution changes. Use spatial only until valid scene motion/depth are available. Frame interpolation must be optional and cannot compensate for stalls, streaming or simulation. Graphics API calls alone do not solve mod CPU bottlenecks or loading screens. Ray tracing is not mandatory; only adopt when fidelity and measured performance support it.

## Execution gates

1. Trace the actual Feral renderer with a controlled fixed tactical scene, native resolution + quality settings, same 221-enabled-mod baseline, same clone save; gather CPU/GPU phase times, pipeline compilation and frame p50/p95/p99. Original save hashes must match. No inference from static imports.
2. Expand the original test renderer to draw representative opaque, alpha-test, blended, skinned, particle and UI workloads, with depth and validated analytically known motion vectors. Capture golden images and frame timing (cold/warm); compare Metal 3 legacy path vs Metal 4 equivalent on identical workloads.
3. Prototype temporal MetalFX in this renderer at multiple resolutions and camera discontinuities, with actual image fidelity and timing; only then interpolation with accurate display cadence. Report generated and real FPS independently.
4. Build native resource/material adapter and shader translator from authorised engine contracts when available. Mod cache invalidation must include ordered package/asset overrides and content hashes, not only mod names; run mod baseline and clean base game separately.
5. Integrate the complete backend in the arm64 engine as modules mature. Full rendering call parity requires the engine source or original implementation of its contracts. It is not an executable-wide string substitution or an injection of MetalFX into the old binary. Never overwrite the Steam installation or claim completion based on this smoke test.

References (Apple primary):
- https://developer.apple.com/documentation/metal/understanding-the-metal-4-core-api
- https://developer.apple.com/documentation/metalfx
- https://developer.apple.com/documentation/metalfx/interpolating-frames-with-metalfx
- https://developer.apple.com/videos/play/wwdc2025/211/
- https://developer.apple.com/videos/play/wwdc2026/357/
