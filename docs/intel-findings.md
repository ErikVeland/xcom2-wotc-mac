# Intel executable: what limits it, and what to try

Static analysis and re-reading of existing traces, 27 December 2026. **No variant below has been run in the game yet.** Addresses are file offsets in the retail executable, SHA-256 `850bd43e…`.

## The executable contains a Metal renderer

The game runs on OpenGL, which macOS translates to Metal. The same executable also contains Feral's Metal device, and a preference selects it.

- `UseMetal` in `Software\IndirectX\Direct3D\Config` is read at `0x19d7030` and `0x19fa893`. When true, `0x186ee70` requests core API 3, and the device factory at `0x18d5250` branches to the Metal constructor at `0x18532a0`.
- That path has its own shader translator (`IdxD3D1xShaderTranslatorMetal`), pipeline caches (`mtl.rp`, `mtl.cp`), presentation through `CAMetalLayer`, and a fallback check for depth formats Apple GPUs lack.
- Game startup reads the value too (`0x543e96`) and adjusts a texture copy setting to match.
- The value is absent from Erik's preferences and from Feral's specification files, so Feral probably never supported it for this game. It may crash or draw incorrectly.

## Where time goes

`intel/thread_summary.py` groups existing `sample` reports by thread. Counts are stack observations, not durations.

| Phase | Observation |
| --- | --- |
| Loading movie (145 s) | The game thread is asleep in a 10 ms polling loop in 82 of 93 samples (control resource patch) and 74 of 87 (allocator build). The loop at `0x18b163`–`0x18b386` repeats until pending work reaches zero; it looks like the engine's texture streaming wait. |
| Same moment | The file thread is in `read` in most samples. Texture uploads queue behind the OpenGL worker, which is compiling pipelines. |
| In game (165–210 s) | The game thread waits for the render thread in about 80–95% of samples. The render thread in turn waits for OpenGL: 27 of 56 active samples in one trace are blocked in `glMapBufferRange`, others in `glGetQueryObject`. |

Speeding up the game thread will therefore not raise the frame rate in these scenes. Earlier allocator, string and file lookup patches worked on the wrong thread for that goal.

## A stale AMD workaround

`EnableScaryPinnedMap` is 0. The executable defaults it to 1 (`0x543add`), and Feral's specification forces 0 only for AMD Navi and Vega GPUs. The preferences record that this AMD rule was applied, so it most likely came from an earlier Mac. Whether it removes the `glMapBufferRange` waits is a hypothesis.

## Variants

`intel/pref_trial.py` clones the verified control profile for every run, changes one preference, and launches it in the existing sandbox. All variants use the RequestResources build `660f9025…`.

| Variant | Change | Question |
| --- | --- | --- |
| `metal` | `UseMetal` = 1 | Does it start, draw correctly and run faster? |
| `control` | none | Reference |
| `pinned-map` | `EnableScaryPinnedMap` = 1 | Less waiting in buffer maps? |
| `shader-filter` | Warm only pipelines ≥ 20 ms | Shorter loading movie, without new stutter? |
| `single-thread-gl` | `UseMTGL` = 0 | Are the OpenGL sync points costing more than threading gains? |

After a normal exit each run writes `result.json` with engine load markers and pipeline counts. `mtl.*` rows confirm that Metal ran. The Metal run shows Apple's performance HUD; OpenGL runs cannot, so compare frame rates with the Instruments capture.

## Load-time accelerator (27 December 2026)

The first Metal run (`metal-01`) reached the menu and Erik reported a sustained 70 fps. It crashed while loading the Turn 2 save, after the map had loaded. The render thread was in `drawPrimitives:…baseInstance:`. The renderer ignores the error from `newRenderPipelineStateWithDescriptor:error:`, so a missing pipeline is the likely cause. The add-on records the real error.

`intel/accel/` is an inserted library that swaps function-pointer entries and edits no code. Shares below are of 2,521 `WinMain` samples from five runs at 8, 25, 45, 65 and 85 seconds. They overlap and are not elapsed time.

| Part | What the traces show | What it does |
| --- | --- | --- |
| `find` | 21% in FindFiles (`0x646910`), nearly all from recursive folder walks | Walks each mod folder once, then answers from memory |
| `loc` | 12% in FileSize (`0x644f00`), nearly all probing localisation files that do not exist | Remembers the misses |
| `alloc` | 14% in `posix_memalign` alone, plus frees. The engine forces 32-byte alignment (`0x539ef0`), which the earlier allocator patch did not cover | Uses mimalloc for the engine's allocator, registered as a system malloc zone |
| `read` | At 125 seconds, 31% waiting in the archive reader (`0x11eb7a0`), while the file thread fills 32 KB requests in 4 KB reads | Asks for 256 KB and reads it directly |
| `metal` | The crash above | Skips draws that have no pipeline and logs the failed shader |

### First run: allocator crash, fixed

`fast-metal-01` aborted during startup, about 12 to 18 seconds after the add-on loaded and before any mod folder was listed, so it says nothing about the other parts. The crash was in the add-on's allocator, not in Metal.

- **Cause:** the game allocates each `std::thread` record with its own `operator new` (`0x53dc4b`). The system's libc++ releases that record with the system `free` when the thread exits. The add-on had redirected only the game's own calls to `free`, so the system rejected the pointer and aborted.
- **Fix:** the add-on's heap is now registered as a malloc zone, so the system's `free`, `realloc` and `malloc_size` recognise its memory from any library. This replaced the redirected calls. If the system does not recognise the memory, the part turns itself off.
- **Test:** `accel-test` now repeats the crashing pattern 2,000 times on the Mac before each launch. It passed on the Mac before the second run.

The engine times saved in that run's `result.json` are wrong. They came from an older log that every copy starts with, and the script now ignores logs that predate the launch.

About 20 seconds passed between launch and the add-on loading. Each trial uses a fresh copy of the game, so this may be macOS checking and translating a new executable, which an installed copy would not repeat. Results now record it as `code_started_s`.

### Second run: slow, not a valid comparison

`fast-metal-02` started, reached the menu and quit normally, with no failed shaders, pipelines or skipped draws. The crash fix held. It was also much slower than `metal-01`, which had no add-on.

| | `metal-01` | `fast-metal-02` |
| --- | ---: | ---: |
| Launch to the engine's own clock starting | about 7 s | about 19 s |
| Engine clock when its log opened | 23.2 s | 49.2 s |
| Engine clock at the saves check | 74.3 s | 142.1 s |
| Menu frame rate, read by Erik | about 70 fps | under 30 fps |

Erik found macOS's `photolibraryd` using a lot of CPU just after the run. The slowdown began before any add-on code ran, which fits a busy Mac. Loading an inserted library could also slow that first step, so the add-on is not cleared. Neither explanation is proven, and the run says nothing about whether the add-on helps.

The run did show that the engine makes about 127 million `realloc` calls before the menu, against 24 million `malloc` calls.

Trials now end known macOS background work before launch, stop if anything else is busy, and record what was busy during the run.

### Fifth run: fast start, and Metal loads the save

`fast-metal-05` used every part of the add-on, on a quieter Mac. It ran for 232 seconds, played a mission and quit normally. Runs 03 and 04 stopped before the game launched.

| | Earlier runs | `fast-metal-05` |
| --- | ---: | ---: |
| Launch to the add-on loading | 17 to 21 s | 4.3 s |
| Engine clock at the saves check | 58.6 to 74.3 s | 36.2 s |
| Launch to end of engine startup | no fair baseline | about 55 s |
| Map load, Turn 2 save | 8.7 to 10.3 s | 8.8 s |
| Loading screen, Turn 2 save | 34.3 to 38.0 s | 31.4 s |

This is one run. macOS had already cached most menu shaders: compiling 1,219 of them took 0.2 seconds, against 63 seconds in `fast-metal-02`. The control run, `control-01`, took 290 seconds to reach the menu while `assetsd` and `storekitd` were very busy, so it is not a baseline.

Erik's observations: about 78 fps in the menu, a loading screen that still stutters below 30 fps, and missions at about 30 fps that feel far smoother than before, with better transitions between movement, shots and reaction scenes.

- **Metal crash:** one pipeline out of 483 failed to build: `output of type float4 is not compatible with a MTLPixelFormatR8Uint color attachment`. The add-on skipped its only draw and the game carried on. An ignored failure like this is the likely cause of the `metal-01` crash. The add-on now also retries such a pipeline with writes to the whole-number target turned off. That retry has not run yet.
- **Frame cap:** the engine settings that limit the frame rate are 62, 72 and 120 fps, so none explains 30 fps in missions.
- **Threaded encoding:** Feral's Metal renderer can record commands on extra threads (`MetalUseThreadedEncoding`). It is off unless the preference exists (`0x185f350`). Whether it works or helps is untested.

Metal runs now save the time of every frame and its GPU time (`frames.csv`), summarised for the menu, loading and mission. `Record a Mission.command` also takes regular stack samples, which slows the game a little, so its times are not comparable with other runs.

`ENGINE READY` marks the end of engine startup, not a usable menu. The menu's own content still loads after it. The next run was timed by hand to show the difference.

### Sixth run: what limits missions

`fast-metal-06` was the same setup with frame times recorded. Erik timed 1:07.4 from launch to a steady menu. Engine startup ended 55 seconds after launch, so about 12 seconds more pass before the menu is steady. Other apps were busy at times, and this run took no stack samples.

| | Frames per second | Median frame | 95th percentile | Median GPU time |
| --- | ---: | ---: | ---: | ---: |
| Menu | 62.6 | 16.7 ms | 25.0 ms | 11.1 ms |
| Loading screen | 26.9 | 33.3 ms | 50.0 ms | 0.5 ms |
| Mission | 31.0 | 25.0 ms | 50.0 ms | 15.5 ms |

- **Quiet scenes:** the GPU needs about 15 ms of each 25 to 33 ms frame, so something on the CPU side sets the pace. Frames also land on 8.3 ms steps, so a frame that just misses one waits for the next.
- **Shots and effects:** in the heaviest 5 seconds the frame rate fell to 18 and the median GPU time rose to 36 ms. Here the GPU is a large part of the cost.
- **Hitches:** 82 of the 241 mission frames over 45 ms had GPU times under half the frame. The run built about 125 new pipelines during the mission, which took about 2 seconds with their shaders.
- **Loading the save:** 31 to 33 seconds in both runs, although file reads took about 28 seconds in this one and 15 in the last. Disk speed is not what sets the load time.

The shader that Metal rejects is `TSolidColorPS_3`, a plain fill used by the game's light propagation volumes. Turning off writes to its whole-number target did not help. The add-on now rebuilds the shader to write the same bits as whole numbers. It also logs the busiest threads every six seconds. Neither has run in the game yet.
