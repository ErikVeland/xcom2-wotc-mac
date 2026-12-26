# Native port feasibility and staged plan (2026-12-27)

## Source boundary

The existing Feral Mac version is Intel-only. Feral shipped XCOM 2 Collection for iOS in 2020 containing WotC and four DLC packs, with desktop/mobile save and character-pool transfer. There is an ARM mobile implementation, but neither that source nor the native desktop C++ engine is publicly available. The official WotC mod SDK is a Windows tool with UnrealScript game logic, native function declarations, engine script interfaces, script compiler and content cooker. It is not the complete native engine source. No source release, third-party permissions, or existing native desktop source access assumed. No outreach now, no public repo, no binary/asset redistribution. No leaked code, no DRM circumvention.

Sources:
- https://www.feralinteractive.com/en/news/earth-has-changed-xcom-2-collection-released-for-ios/
- https://www.feralinteractive.com/en/news/squad-goals-cross-platform-capabilities-in-the-xcom-2-collection/
- https://downloads.2kgames.com/xcom2/uploads/pdfs/XCOM2_SDK_QuickStart_2.pdf
- https://www.feralinteractive.com/en/faqs/xcom2warofthechosen/1.3/steam/
- https://github.com/X2CommunityCore/X2WOTCCommunityHighlander
- https://github.com/Tartam560/xcom2-wotc-requestresources-fix
- https://developer.apple.com/documentation/apple-silicon/about-the-rosetta-translation-environment
- https://developer.apple.com/documentation/xcode/monitoring-your-metal-apps-graphics-performance/
- https://github.com/Zertrox123/x64-mac-recomp
- https://github.com/BareMetalVI/BareMetalVI

## Route comparison
1. Local x86 Mach-O patch: highest evidence and shortest path to immediate tactical loading improvement, retain existing engine and all game interfaces. Does not remove Rosetta or solve renderer bottlenecks. Separate benchmark only.
2. More targeted legacy-port performance work: use Instruments/Metal Performance HUD with fixed resolution, frame interval p50/p95/p99, FPS, shader compiles, GPU time, CPU activity, disk and memory pressure. Compare native resolution vs controlled pixel count, selective SSAO/DOF/shadow changes without degrading graphics needlessly. Study resource scheduling and render wait before attributing latency. Original unmodified saves, same mods and same mission. Compare warm/cold loads.
3. Source-backed independent native reconstruction: use authorised SDK UnrealScript and public interface definitions as behavioural contracts; create original arm64 C++/Swift components implementing the minimum native runtime. Keep a strict boundary between reference material and authored code. Full engine source not available, so this is substantial independent reimplementation, not recompiling a turnkey source tree. Start with deterministic resource/event, serialisation and package metadata tests; no gameplay claims before actual parity.
4. Static recompilation: experimental tooling largely targets Windows PE and Linux ELF; existing Feral Mach-O needs loader/relocations, ObjC and C++ ABI, exception/unwind, dispatch, indirect calls, threading and native libraries. Run self-authored tiny Mach-O translation fixtures first; reject tools whose supported format doesn't match. Rosetta baseline matters; recompilation may not optimize algorithmic or renderer bottlenecks. No pirated source or public build.
5. Native rendering: build an original Metal test scene with matched workload (geometry, lighting, texture streaming), not a fake XCOM demo. The Feral binary links Metal/OpenGL and has D3D interface RTTI and Intel libraries (including Oodle and Steam); determine active rendering via actual traces, not imported framework guesses. Native Oodle/Bink/Scaleform/FMOD/PhysX solutions and asset formats require separate evidence and permission/available licensed runtime. Do not redistribute proprietary libs.
6. Full source build: if Erik later chooses cooperation, Feral's iOS and Mac sources are best foundation. Not a current workstream. Their ARM64 ROME II restoration is a useful precedent, not evidence of XCOM port plans.

## Phase gates
A. Baseline and regression harness: frozen build, private backups, fixed representative strategy-to-mission scenario and test save; three warm and three cold runs each. Baseline launch, mission pre-load, loading screen, time to controllable first turn. 3440×1440 target 60 FPS/p95 16.7 ms and p99 33.3 ms (aspirational targets, not measured).
B. Native resource event: already passed original component benchmarks and x86 swap helper. Compare exact archetype list order, duplicates, missing resources, equipment and first-turn visibility in isolated actual gameplay. No modifications to production, no original campaign saves used directly.
C. Authorised SDK: obtain minimal WotC Development Tools via Erik's licensed Steam account if available; app 602410, minimal content rather than full asset depot, outside repo. Inspect access/licence before import. Enumerate native declarations and script packages; use source reference for original interface adapter, not unlicensed full C++.
D. Portable runtime: deterministic names/objects/reference graph, package metadata, event argument semantics, asset streaming scheduler, VM core test harness. Written using synthetic fixtures; prove stable results across arm64 and x86 with tests. Explore existing authorised package parser rather than copying proprietary code. 
E. Native renderer: original Metal geometry scene, GPU timestamps, texture formats and async asset cache. Input, audio, UI, controller, window management and file sandbox. Private local game assets may be used only through authorised installed library where explicitly needed; never publish.
F. Integration and parity: WotC and base game, DLC, saves and character pools, Workshop mods, stable deterministic replay, native ARM64 only, 4K/ultrawide visual quality, mouse/keyboard/controller, game state integrity. Validate 1-hour, 4-hour, and end-to-end campaign; clear blockers and no publication without explicit new approval.
