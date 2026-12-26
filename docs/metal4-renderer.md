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

## Moving-scene temporal milestone

`tests/metal4_temporal.m` compiles an original MSL vertex/fragment pipeline with the Metal 4 compiler and draws two instanced quads (stationary checkerboard and independently moving foreground), with a native depth attachment, per-pixel motion attachment, subpixel jitter, explicit resources/argument table, and MetalFX temporal output. It uses 320×180 internal resolution and 640×360 output, no game assets. The analytic test uses MetalFX's current-to-previous pixel motion convention (a +5,+2 object shift produces −5,−2), and checks the corresponding GPU-readback depth values 0.2/0.8, motion and foreground/background colours. It requests history reset on first frame and on a discontinuous relocation/recolour, checks old-location background and all output components for finite values. Two 12-frame runs passed on the M4 Pro. This checks representative interior samples and a cut, not all edge/disocclusion quality or complex game geometry. The second run's warmed-frame serial render+scale CPU wall time including two GPU fence waits was 0.977–3.824 ms; cold first frame 24.549 ms (first-ever run 392.523 ms). This is deliberately not a GPU-only measure, not a frame loop with presentation and not a game FPS result.

Reproduce from the workbench:
```sh
xcrun clang -O2 -fobjc-arc -arch arm64 -mmacosx-version-min=26.0 \
  -framework Foundation -framework Metal -framework MetalFX \
  tests/metal4_temporal.m -o build/metal4_temporal
build/metal4_temporal
```

Next: separate native-output UI overlay from temporal history, prove edge/disocclusion quality and jitter convention with unjittered reference frames, add realistic opaque/material/alpha/mesh workloads, and collect actual GPU timestamps on equivalent workloads. Whole-game rendering, native engine integration, mod-aware cache and actual XCOM performance remain unverified.

## Native-resolution HUD and actual GPU timing milestone

The same original Metal 4 fixture now has a separate native-output render pass after MetalFX temporal reconstruction. It reads the scaled scene texture using exact integer output-pixel coordinates and writes to a different full-resolution target. This preserves the temporal history as scene-only. A moving one-pixel white cross and a translucent panel with a one-pixel border test opaque and linear-colour composition. The CPU compares every RGBA output component against a separate reference based on the uncomposited output and exact shape coverage. The current cross covers 13 pixels and the panel 1,515; no old cross footprint can survive outside those coordinates. The test does not encompass actual game text, video, HUD layouts or tone mapping.

Both the 320×180 → 640×360 fixture and the actual display's 2580×1080 → 3440×1440 quality tier (56.25% of scene pixels) passed 12 frames each. The ultrawide case verified 59,443,200 output pixels (237,772,800 colour components) per run, plus the existing scene motion, depth, cut reset and finiteness assertions. It passed with Metal API validation enabled and without it. No visual game assets or game process were involved.

The test now records actual GPU counter timestamps from a Metal 4 timestamp heap, checks nonzero monotonic timestamps and uses the device's timestamp frequency. Each serial GPU submission brackets scene rendering, MetalFX and the HUD separately. This is a diagnostic boundary interval, not an isolated shader-cycle estimate, and CPU wall time includes three fence waits (but not the later readback). The normal ultrawide run's eleven warmed frames showed:
- scene GPU interval 0.037–2.116 ms;
- MetalFX GPU interval 3.179–12.329 ms;
- HUD GPU interval 0.195–2.890 ms;
- serial CPU render+scale+HUD wait 4.427–14.430 ms.

The separate API-validation run's scale intervals were 3.256–7.167 ms and serial CPU waits 5.051–8.808 ms. The spread is a reason to collect longer repeated work under controlled load, not to promise a game frame rate. These numbers are not the performance of XCOM, a frame budget guarantee, or a comparison to Feral's renderer. The original install and actual mod workload remain unchanged.

Reproduce:
```sh
xcrun clang -O2 -fobjc-arc -arch arm64 -mmacosx-version-min=26.0 \
  -framework Foundation -framework Metal -framework MetalFX \
  tests/metal4_temporal.m -o build/metal4_temporal
build/metal4_temporal
MTL_DEBUG_LAYER=1 build/metal4_temporal --ultrawide
build/metal4_temporal --ultrawide
```

Next: compare a static and moving image against unjittered native-resolution reference geometry at edges/disocclusions, establish a reliable frame-timing harness under controlled load, and carry ordered mod asset/material keys into native shader/pipeline caching. Actual game renderer and full engine fidelity are still open.
