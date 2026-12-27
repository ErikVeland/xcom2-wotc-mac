# Feral's Metal renderer: handover for the native port

For Codex, or anyone working on the native port. It collects what is known about the Metal renderer inside Feral's Intel build, so nobody has to guess or repeat the work. Evidence and run details are in [Intel findings](intel-findings.md). General lessons are in [port lessons](port-lessons.md).

Each point is marked **run** (seen in the game), **code** (read from the executable) or **guess**.

## What it is

- The Intel game contains a complete Metal renderer that Feral never turned on for this game. One preference, `UseMetal` = 1 in `Software\IndirectX\Direct3D\Config`, selects it. **Run.**
- It runs the menu, a full mission, the Avenger and the world map with all 221 mods. **Run.**
- The engine still speaks Direct3D 11. Feral's layer translates the calls and the compiled shaders to Metal while the game runs. Shaders go to Metal as source text. **Run.**
- So the frame's passes, shaders and formats are the desktop game's own. That makes it a good reference for the port. Whether every effect draws correctly has not been checked against OpenGL or Windows.

## How a frame works

| Fact | Support |
| --- | --- |
| The game thread prepares a frame and one render thread encodes nearly all of it. In a mission the game thread uses about a quarter of a core | Run |
| The engine waits for the graphics chip at the end of every frame, at `0xc9e350`. This took 62% of the render thread's time in a mission. With that wait removed, it waits as long for the previous frame's visibility tests, at `0x108f4cf` | Run |
| Median graphics time in missions at 3440×1440 was 15.5 and 18.8 ms in two runs, and up to 36 ms in the heaviest 5 seconds of effects | Run |
| The picture goes to a `CAMetalLayer` through `nextDrawable` and `presentDrawable:` | Run |
| Encoding on extra threads exists (`MetalUseThreadedEncoding`) but is off by default | Code, untested |
| Constant buffers start at `buffer(0)`. The one saved pipeline has its vertex data at buffer 30 | Run, one example |

## Shaders and pipelines

- **Naming:** each translated shader starts with a comment that gives the shader model, a checksum and the engine's name, such as `TSolidColorPS_3__LightPropagationShaders`. The function is `fragment_main_` or `vertex_main_` followed by the checksum, so a pipeline can be traced to its engine shaders.
- **Cache:** `F3DWarmer.db` is an SQLite file. Its `objects` table lists shaders (`d3d.vs`, `d3d.ps`, `d3d.gs`, `d3d.cs`) and pipelines (`mtl.rp`, `mtl.cp`, `gl.rp`). `dependencies` holds the 16-byte ids of a pipeline's shaders. `state` holds the id of a compressed record in the `state` table.
- **Size:** a mission, the Avenger and the world map used 905 Metal pipelines and about 1,950 shaders.
- **OpenGL records do not replace Metal ones:** 5,426 OpenGL pipelines are on record from earlier play, but only 194 of 548 Metal pipelines used the same pair of shaders.
- **Cost:** a shader or pipeline built during play stops the frame. The longest single pipeline took 173 ms. macOS keeps built pipelines, but one later run had to build the menu's shaders again and spent about 11 seconds on it, so do not depend on that cache.

## Traps to avoid

1. **Do not copy the wait at the end of the frame.** Keep two or three frames in flight with separate per-frame buffers.
2. **Whole-number targets need whole-number outputs.** `TSolidColorPS_3` writes `float4` to three targets, and the third is `R8Uint`. Metal rejects that pipeline. Declaring the output `uint4` and writing `as_type<uint4>(value)` works. **Run.**
3. **Check every pipeline for failure.** Feral's code ignores the error and draws anyway, which is the likely cause of the crash in `metal-01`.
4. **Keep the window out of the frame loop.** The engine asks the main macOS thread for the window position every frame, and has frozen for up to a second waiting for it. **Run.**
5. **Give each frame the same time on screen.** At 36 fps on a 120 Hz display, frames alternated between 25 and 33 ms, which looks like stutter. **Run.**

## Getting more from it

`intel/launchers/4 - Record a Mission.command` runs an isolated copy and saves, in the run's `Accel` folder:

- `library-NNNN.txt`: every shader as Metal source
- `descriptor-NNNN.txt`: every pipeline's formats, blending and vertex layout
- `accel.log`: every slow frame with its causes, and where the main threads were

The shader capture is new and has not run in the game yet. These files come from the game. Keep them on the machine that made them, and never commit them.

The hooks are in [`accel.c`](../intel/accel/accel.c), under `metal`. Addresses there are offsets into the retail 1.3.2 executable.

## Not known yet

- How much frame rate returns once the wait is removed. The fix is built, not run.
- Why the main macOS thread stalls.
- Which passes and effects cost the most graphics time.

## Fidelity

To be added: what Feral's renderer shows about matching the desktop picture.
