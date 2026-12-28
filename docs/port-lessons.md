# Lessons for the native port

What the Intel game's loading and stutter teach about building the ARM64 and Metal version. The evidence is in [Intel findings](intel-findings.md). Each lesson says how well it is supported.

## Avoiding stutter

| Lesson | Why | Support |
| --- | --- | --- |
| Let the processor and the graphics chip work on different frames at the same time | The engine waits for the chip at the end of every frame. That wait filled 62% of the render thread's time in a mission. Removing only that wait moved it to the visibility tests of the previous frame, so read those at least two frames late | Measured in two runs |
| Never make the game thread wait for the main macOS thread | Asking it for the window position every frame caused freezes of up to a second | Measured in one run |
| Do not give the app a Services menu, or fill it lazily | A key press made macOS fill it, and the main thread waited 3 s for the Shortcuts app | Seen once |
| Never build a pipeline or shader on the thread that draws | New effects cost up to 1.7 s of building across a 30 s firefight, and single pipelines took up to 173 ms | Measured in one run |
| Test that shipped shader lists are used on every graphics chip | Feral ships 6,061 shaders to build early, but a filter rejects them all on Apple chips | Read from the code and matched by one run |
| Ship the full pipeline list and build it at install or first launch | macOS made known pipelines nearly free: 291 took 0.07 s in total, while 79 new ones took 1.1 s | Measured in one run |
| Choose a frame rate the game can hold and present at that pace | At 36 fps on a 120 Hz display, half the frames differed in length from the one before | Measured. Whether an even 30 feels better is untested |
| Log every slow frame with its cause from the first playable build | An average of 31 fps hid 34 frames of 100 ms or more, a tenth of mission time | Measured |
| Budget effects on the GPU separately | Median GPU time went from about 15 ms to as much as 36 ms in heavy fire at 3440×1440 | Measured in one run |
| Do not pause play to load or to clean up | Garbage collection stopped the game for 0.12 to 0.2 s every 15 seconds | Measured in one run |

## Loading with 221 mods

| Lesson | Why | Support |
| --- | --- | --- |
| Index all mod folders once, at startup | Each folder was listed several times. 2,352 walks answered 8,474 requests in 0.8 s | Measured |
| Remember which files do not exist | 602 missing text files were looked up about 244,000 times before the menu | Measured |
| Compare names by prepared key, not letter by letter | One early trace counted 86.7 million letter comparisons | Measured count, one test of the gain |
| Read in large blocks and sleep while waiting | The game read 32 KB at a time in 4 KB pieces, and polled 26.8 million times for the results | Measured count |
| Grow arrays in steps and avoid forced 32-byte alignment | The engine resized memory 132 million times before the menu | Measured count |
| Do not expect faster storage to fix save loading | File reads took 28 s in one run and 15 s in another, but the loading screen differed by 1.8 s | Two runs |

## Metal differences from Direct3D 11

- Direct3D lets a shader write raw bits to a whole-number target. Metal rejects the pipeline. `TSolidColorPS_3` writes `float4` to an `R8Uint` target and must declare `uint4`.
- Check the result of every pipeline build. Feral's renderer ignores a failure and draws anyway, which is the likely cause of the crash in `metal-01`.

## Still open

- How much of the wait for the graphics chip turns into frame rate once it is removed.
- Why the main macOS thread stalls for up to a second.
- What fills the 31 to 33 second loading screen.

The next recorded run is meant to answer the first two.
