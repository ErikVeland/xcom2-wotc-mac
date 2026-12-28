# Intel executable: what limits it, and what to try

Findings from 27 December 2026, oldest first. The first sections come from reading the executable and earlier traces. The numbered runs further down are results from the game. Addresses are file offsets in the retail executable, SHA-256 `850bd43e…`.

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

The shader that Metal rejects is `TSolidColorPS_3`, a plain fill used by the game's light propagation volumes. Turning off writes to its whole-number target did not help. The add-on now rebuilds the shader to write the same bits as whole numbers. It also logs the busiest threads every six seconds. Neither had run in the game when this was written.

### Loading so far

| | First baseline (11:35) | Runs 05 and 06 |
| --- | ---: | ---: |
| Launch to menu, timed by Erik | about 119 s | 67 s (run 06) |
| Engine clock at the saves check | 65.4 s | 36.2 and 38.0 s |
| Loading screen, Turn 2 save | 37.2 s | 31.4 and 33.2 s |
| Map load, Turn 2 save | 9.9 s | 8.8 and 8.9 s |

Same save and mods, but the runs were hours apart and differ in renderer, caches and background load. This is not a controlled comparison.

Two earlier fixes were missing from those runs and are now parts of the add-on:

- **`text`:** the engine calls the system's locale-aware `__tolower` for every letter it compares. The add-on answers for ASCII and passes everything else on. The same idea as an executable patch cut the map load from 10.5 to 8.0 seconds and the loading screen from 37.1 to 35.1 in one pair of runs. That patched executable later crashed once at startup, for a reason never found. The add-on changes no code, so it is a different implementation of the same idea.
- **`wait`:** the game thread spins while the file thread fills its buffer, 26.8 million times in one run. After 200 microseconds, every 16th check now pauses for 25. In one pair of runs the loading screen went from 34.5 to 32.7 seconds and the map load from 9.2 to 9.8.

### Stutter: two separate problems

From the frame times of `fast-metal-06`, after loading:

- **Hitches:** 34 frames took 100 ms or longer. They add up to 9.7 of the mission's 99 seconds. In nearly all of them the GPU was idle for most of the frame.
- **Uneven pacing:** in seconds without a hitch, the game ran at 36 fps, but 61% of frames lasted 25 ms and 31% lasted 33 ms. Half of all frames differed in length from the one before. This looks like stutter even when nothing is slow.

What is known about the hitches:

- **During shots:** from 261 seconds on, frames over 100 ms added up to 2.9 seconds. Building new shaders and pipelines took 1.7 seconds in the same stretch, so it could explain up to about 60%.
- **Earlier hitches:** building pipelines took almost no time around them, and little was read from disk. Their cause is unknown.
- **Garbage collection:** the settings ask for it every 15 seconds. No regular hitch at that interval was found in this run. The eighth run, which timed it directly, found one.
- **Remembering pipelines between runs:** of the pipelines first used in the mission, 291 of 370 were already known from run 05, and took 0.07 seconds in total. The other 79 took 1.1 seconds. Saving the list would not help much. Building first-time pipelines ahead of time would.

`4 - Record a Mission` now logs every frame over 60 ms with the time spent building pipelines, compiling shaders, collecting garbage, reading files and waiting for the display. It also records where the game and render threads were during the frame. `6 - Even Pacing` holds each frame on screen for the same time, at 30 fps. Neither has run in the game yet.

### Seventh run: the game and the graphics chip take turns

`record-01` played the Turn 2 mission to its end, then the Avenger and the world map, for 621 seconds. It exited normally. The Mac was busy: Codex, `clang` and other apps used several cores at times, so its frame rates (menu 49, mission 24) are lower than in run 06 and should not be compared with it.

**Main finding.** At the end of every frame the engine waits for the graphics chip to finish (`0xc9e350` to `0xc9e37a`). It spins on the clock while it waits, which is why the render thread looks fully busy.

| Render thread in the mission, 858 regular samples | Share |
| --- | ---: |
| Waiting for the graphics chip | 62% |
| Preparing frames | 37% |
| Other | 1% |

The game thread used only about a quarter of a core. So neither processor work nor graphics work alone sets the pace: the engine does one, then the other. Doing both at once should bring a frame down to roughly the longer of the two. The median graphics time was 18.8 ms, against a median frame of 33.3 ms.

The new `overlap` part answers that one wait at once. Metal still limits how far the game can run ahead, because the layer has three images to draw into. The cost is up to about two frames of extra delay between input and picture. The eighth run below shows what happened.

**What fills the slow frames.** Mission frames over 60 ms, 791 of them, 71.5 seconds in total:

| Render thread during slow frames, 1,591 samples | Share |
| --- | ---: |
| Preparing frames | 36% |
| Waiting for the game thread | 28% |
| Building shaders or pipelines | 21% |
| Waiting for the graphics chip | 16% |

- **Freezes of 0.6 to 1 second in play:** at least four had one cause. Each frame, the game thread asks the main macOS thread where the window is (`0xfd70b0`), and waits when that thread is busy. The recorder now watches the main thread too, to find out why.
- **Garbage collection:** 11% of the samples where the game thread was awake in a slow frame. The timer for it did not start, because the engine already uses the callback the add-on wanted. It now looks for a free one.
- **Repaired shader:** the light propagation fill now builds, and no draw was skipped.
- **Loading:** 35.9 seconds for the save and 35.4 for the return to the Avenger, on a busy Mac. The `text` and `wait` parts ran without trouble but show no gain here.

### Eighth run: the wait moved, and garbage collection does cause a regular hitch

`record-02` (249 seconds, exit 0) was the first run of the `overlap` part. Erik saw about 25 fps whatever they did. The recording gives three reasons.

**1. The wait moved.** The end-of-frame wait is gone, but the render thread now waits just as long at the start of the next frame, for last frame's visibility tests (`0x108f4cf`, through `0xc89bb0`).

| Render thread, last 90 seconds, regular samples | Share |
| --- | ---: |
| Waiting for visibility tests | 73% |
| Waiting at the end of the frame | 0% |

So the first version of this fix gained nothing. Unreal has its own answer, made for two graphics chips drawing alternate frames. When `GNumActiveGPUs` (`0x32ffb68`) is above one, it skips the end-of-frame wait and keeps three frames of visibility tests, reading the oldest. Splitting textures between chips has a separate switch (`0x356c75c`), which stays off. The `overlap` part now sets that count to two at startup and no longer intercepts any call. Objects can become visible up to one frame later than before. This version has not run in the game yet.

**2. The graphics chip has more work than in earlier idle scenes.** Its time per frame was steady at about 15 ms for the first 30 seconds in the mission, then rose to about 27 ms and mostly stayed there. The game draws at 3440 x 1440. At 27 ms, about 37 fps is the most any fix to the waiting can give. What causes the jump is unknown.

**3. Garbage collection stops play every 15 seconds.** The repaired timer shows 120 to 204 ms at 134, 149, 164, 184, 200 and 216 seconds. The analysis of `fast-metal-06` above said that no regular hitch showed up, which was wrong. New test copies, except the control, now collect every 120 seconds (`TimeBetweenPurgingPendingKillObjects`). The cost is that unused objects stay in memory longer.

One 217 ms frame spent 183 ms compiling shaders.

### Built after the eighth run, not yet run in the game

- **`menu` part:** in `record-02` the main macOS thread stood still for 3 seconds, as Erik quit the game. A key press made macOS fill the Services menu, and macOS asked the Shortcuts app for its list and waited for the answer. The add-on now gives macOS an empty menu that is not on screen. This may also explain the freezes of 0.6 to 1 second in `record-01`, where the game thread waited for the main thread. That run did not record the main thread, so it is not confirmed.
- **`passes` part:** every 3 seconds, it times each render pass of one frame on the graphics chip, and logs its size, formats, and what it loads and stores. This should show what takes graphics time from 15 to 27 ms. No new shaders were built when that jump happened, so the cause is more of the same work, not a new effect.
- **`7 - Lighter 3D Image`:** draws the 3D scene at 75% of the width and height, which is 56% of the pixels, and enlarges it. It changes the picture, so it is a separate choice and not a fix. It also shows how much of the graphics time depends on resolution.

- **`prefetch` part:** in `record-02` the game read 15.9 GB from the external drive, and those reads took 46 seconds in total. While the save loaded, the game thread spent about 40% of its time waiting for the file thread. The add-on now lists which megabytes of the shared game and mod files each run reads, in the order needed. The launcher keeps that list for the next run, where three background threads read the same data ahead, so macOS can already have it in memory. They stay at most a third of the Mac's memory ahead of what the game has used, and the first run only makes the list. In `shaders-01`, starting the game and building the shaders read 7.2 GB, 6.5 GB of it distinct. The saving is unknown until two runs are compared. It may be small: reads took 28 seconds in one earlier run and 15 in another, with much the same loading time. The installed game's files are only read.

A first lead on graphics cost: 226 of the 472 pipelines in that run write five RGBA16Float targets at once. That is 40 bytes per pixel, or about 198 MB for each full-screen load or store at 3440 x 1440. If the frame is split into many passes, this copying could be a large share of the time.

New shaders still stop play the first time they appear. In `record-01`, slow mission frames spent 5.8 seconds compiling shader source and 4.7 seconds building pipelines, out of 71.5. Building them in the background would need changes deep in Feral's renderer, and skipped objects could stay missing.

### Feral's own shader list is ignored on Apple graphics chips

The game keeps a list of shaders to build early, in `F3DWarmer.db`. It comes with 6,061 shaders, and grows as the game is played.

- **Why it is ignored:** each entry says which systems it is for, in five fields. The game asks for `filter2 & value`, or for `filter2 == 0` when its own value is zero (`0x189f9a0`). On this Mac the value is zero. The entries that came with the game have -1, meaning any system, so they never match.
- **What that costs:** in `record-02`, 1,098 shaders in the list matched and were built at the menu. Another 305 were first built after that. The list already held 263 of them, or 86%, with their code.
- **What it is not:** `LazyShaderCreation` looks like a setting for this, but the game stores its value and never reads it.

`8 - Prepare Shaders` corrects those fields in its own copy, so that the game should build all 6,210 different shaders at the menu. macOS normally remembers the results for later copies: 1,524 shaders took 0.38 seconds in `record-02`, after 19.5 seconds for 1,955 in `record-01`. The other launchers keep the short list, because building the long one at every start would slow the menu.

Three limits. This covers shader source, not pipelines, so it could remove up to about half of the first-time stutter. Shaders added by mods that have never been used are not in the list. And macOS forgot its results once, between `fast-metal-06` and `record-01`, for an unknown reason, so this may need repeating. It has not run yet.

The five-minute start of `fast-metal-02` fits the same picture: 1,219 shaders took 63 seconds of compiling, on a busy Mac with nothing remembered.
