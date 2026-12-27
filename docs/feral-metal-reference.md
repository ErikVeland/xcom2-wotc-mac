# Feral's Metal renderer as a reference for the native port

The desktop Mac game contains a working Metal renderer, off by default. It draws the real menu and missions with the game's own shaders. That makes it the best reference for how the native port should look, and a source of exact inputs for it. Evidence is from run `record-01` on 28 December 2026 (Brisbane): menu, one mission, the Avenger and the world map. See [Intel findings](intel-findings.md).

## What one Metal run leaves behind

Feral's shader database, `F3DWarmer.db`, records every Direct3D shader under its engine name, and every Metal pipeline with its render targets and blending. [`feral_metal_inventory.py`](../tools/feral_metal_inventory.py) reads it. After `record-01` it held 905 Metal draw pipelines and one compute pipeline.

```sh
python3 tools/feral_metal_inventory.py F3DWarmer.db                          # passes and render targets
python3 tools/feral_metal_inventory.py F3DWarmer.db --shader TileDeferred    # textures and constants a shader uses
```

The tool prints names and layouts, never shader code. Keep the database local: it contains the game's shaders.

## The frame it draws

Names and formats come from the database. The order is inferred from what each shader reads, not from a frame capture.

| Step | Engine shader | Writes |
| --- | --- | --- |
| Depth | `DepthOnlyPixelShader` | Depth32Float_Stencil8 |
| Materials | `BasePassPixelShader`, 409 pipelines | Five RGBA16Float targets |
| Ambient occlusion | `AmbientOcclusionShader`, `TiledAOShader` | RGBA16Float, R32Float |
| Ambient light | `TXComWorldAmbientApplyPixelShader` | RGBA16Float, blended |
| Lights | `FTileDefferedComputeShader` (engine's spelling), `DeferredLightShaders` | Compute output buffer; RGBA16Float, blended |
| Transparent surfaces | `BasePassPixelShader`, 198 blended pipelines; distortion | RGBA16Float, blended |
| Bloom, focus, grading | `X2BloomReconstructPixelShader`, `DOFAndBloomGatherPixelShader`, `LUTBlender`, `UberPostProcessBlendPixelShader` | RGBA16Unorm and RGBA16Float; RGBA8Unorm for the grading table |
| Edges and interface | `FXAAShader`, `GFxPixelShader` | RGBA8Unorm or RGBA16Unorm |

## Where the native preview falls short, and what fixes it

The preview is an interactive menu with one fixed camera. It textures 55 of 66 sections and uses stand-in material values. In order of expected visual gain:

| Gap in the preview | Exact source in the desktop game | Effort |
| --- | --- | --- |
| One roughness for every surface and no highlights | The five outputs of the original material programs. The port already runs these for the floor, matching its reference bit for bit | Extend to the other materials in the scene |
| No ambient light, so unlit areas are near black | `TXComWorldAmbientApplyPixelShader`: ambient cube map, reflection table, occlusion and `AmbientIntensity` | New pass |
| Lighting uses a mobile kernel, which is not what the desktop runs | `FTileDefferedComputeShader`. It also reads transmission, emissive, light attenuation, the reflection table and two visibility volumes | Replace the pass |
| Plain sRGB conversion, so no bloom or colour grading | `UberPostProcessBlendPixelShader` with its grading table, and `X2BloomReconstructPixelShader` | New passes |
| Interface drawn by the host as a bitmap | The `GFxPixelShader` family: solid, gradient, texture and text | Replace batch by batch |

The gain ranking is a judgement from the preview image. No matched picture of the original menu exists yet, so none of it is measured.

## Use the translated shaders instead of writing a translator

The port's Direct3D shader reader covers about a dozen kinds of instruction. The desktop lighting shader alone uses more than 50. Feral's renderer has already translated every shader it draws with into Metal source, and passes that source to macOS as text.

The add-on's `shaders` part saves that text. `7 - Save Shaders.command` runs it in an isolated copy. Reaching the menu should be enough for most: in `record-01`, 1,217 of 1,955 shaders had been built before the save was loaded. The part is built but has not run in the game.

```sh
python3 tools/feral_metal_inventory.py F3DWarmer.db --msl Accel    # name each saved shader
```

Each translated function is named after the checksum of the original shader, so saved files match engine names exactly. This was checked on one shader, `TSolidColorPS_3`. Saved shaders are game code: they stay on the Mac and never enter this repository.

The desktop game is the right source for these. It is the version the port must match, and it is the owner's own copy.

## What the current Metal game is not drawing

The tested profile turns off dynamic shadows, screen-space reflections, temporal anti-aliasing and subsurface scattering, and `record-01` used no pipeline for any of them. Those settings date from the OpenGL renderer. Two consequences:

- **For the game:** the settings can be tested again on Metal, one at a time, once the wait for the graphics chip is gone. Shadows also cost processor time, so expect them to be the most expensive.
- **For the port:** a picture taken with this profile is not the game at full quality. Take the reference with the highest settings.

The one shader Metal rejected, a light propagation fill, is now repaired, and `record-01` skipped no draws.

## Next steps

1. Run `7 - Save Shaders` to the menu, and take a screenshot there at the highest settings.
2. Light the native menu with the desktop ambient and light shaders, fed by the original material outputs.
3. Compare with the screenshot at the same camera and resolution before adding post-processing.
4. Record one frame with Xcode's Metal debugger for exact pass order and constant values. Whether it works with a game running through Rosetta is untested.
