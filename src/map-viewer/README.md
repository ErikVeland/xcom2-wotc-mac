# Gatecrasher map viewer

Draws the map of XCOM 2's opening mission with Metal 4, straight from your own installed copy of War of the Chosen. It is a test bed for the native port's map loading and drawing. You can also fight a small battle on it: four rookies against three ADVENT troops, with simplified rules written for this project. It is not the game.

`pack.py` does what the game does when a mission loads. It reads the plot `Plot_CTY_Gatecrasher_Plaza`, fills each building slot and road piece with a map the game allows there, and writes one pack file. `viewer` draws that file.

## Use

You need an Apple silicon Mac with macOS 26, Xcode 26, Python 3.10 with NumPy, and a decompressor for the game's packages. The decompressor is not included. Any program works if it repeats this: read a little-endian `u32` packed size, a `u32` raw size and the packed bytes, then write one status byte (1 for success) and the raw bytes.

```sh
python3 pack.py GAME_FOLDER DECOMPRESSOR gatecrasher.pack
sh build.sh
./viewer gatecrasher.pack
sh build.sh test            # checks the battle rules
./viewer gatecrasher.pack --shot picture.png --frames 200   # saves a picture and prints GPU times
./viewer gatecrasher.pack --moment shot --shot picture.png   # also squad, walk, enemy and fallen
python3 -m unittest test_scene test_tiles test_recipes test_skeletal
```

`GAME_FOLDER` is the folder that holds `cookedpcconsole` and `config`. Packs and pictures contain game art, so keep them to yourself. Git ignores both here.

## Play

Click a tile to move, or a soldier to select one. Tab picks the next soldier. F aims at an enemy and 1 fires. 2 is overwatch, 3 reloads, 4 hunkers down, and Return ends your turn. R starts again after a battle. WASD moves the camera, dragging or Q and E turns it, and scrolling zooms.

Health, aim, mobility and weapon numbers come from your game's settings files. The values are for Veteran difficulty. There is no concealment, grenades, abilities, climbing, destruction or mission objective yet.

## Soldiers

`skeletal.py` reads the game's skeletal meshes and animations. `figures.py` follows the game's pawn, body part and weapon archetypes to build a rookie, a trooper and an officer. Each part keeps its own rest pose. The pack stores four clips for each soldier, as one bone matrix for each bone and frame: idle, run, fire and fall.

The viewer mixes the two nearest frames, and fades from one clip to the next in 0.15 seconds. The vertex shader then moves each corner with up to four bones. Soldiers walk at the speed of the run clip, 580 units a second, so their feet do not slide. They have their own shadow map, which is drawn again for each frame and fits closely around the soldiers in view.

## Materials

`recipes.py` reduces each of the game's base materials to one of seven families: props, painted layers, alien props, plants, glass, unlit signs and soldiers. `Shaders.metal` has one short function for each family and one lighting function for all. The rules come from the material parameters and switches in the game's packages, and from a study of its compiled shaders. The code is new.

- **Props:** the mask texture holds reflectance, occlusion, tint area and glow area in red, green, blue and alpha. The colour texture's alpha is roughness.
- **Painted layers:** vertex paint and a mask blend two or three full surfaces. Many placed objects have their own paint, and the pack keeps it for each object.
- **Plants:** the mask's blue channel cuts the leaves out, and green lets light through.
- **Glass:** opacity thins the reflection as well as the colour.

`pack.py` prints the number of materials for each base, and every material that lacks something it needs.

## What is approximate

- Standing places, cover and steps are estimated from the drawn meshes by `tiles.py`. They have not been compared with the game's own tile data. Ladders, climbing and jumping are missing.
- The building and road choices are one fixed, legal set. The game picks them at random.
- Lighting is one sun, one shadow map and a plain sky, not the game's lighting.
- Strength of lights and signs in daylight is one guessed number, `glow_scale` in `Shaders.metal`.
- Sign screens, water, vehicle glow and the sunlight that passes through leaves follow the right inputs with guessed arithmetic. Nothing moves yet.
- Damage is not drawn. Props and buildings turn to rubble where their painted alpha is low, and 16 placed objects use that.
- The mask channels of armour, skin, eyes and hair are read from the textures and parameter names, because no captured shader shows them. The strength of skin highlights and the shading of hair are guesses. Cloth fuzz and light through skin are missing.
- All rookies share one face, one haircut and the default armour colour. Eyelashes and the small changes that the game adds to each face are missing.
- The officer's cape keeps one shape at a guessed angle. In the game it moves as cloth.
- Soldiers aim level, stand in one pose in and out of cover, and can fall through a wall behind them. Enemies show one tracer for three volleys.
- Doors and other skeletal scenery, decals, light cards and effects are left out.
