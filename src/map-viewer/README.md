# Gatecrasher map viewer

Draws the map of XCOM 2's opening mission with Metal 4, straight from your own installed copy of War of the Chosen. It is a test bed for the native port's map loading and drawing. You can also fight Gatecrasher's battle on it: four rookies against two ADVENT groups, by the game's own rules as far as [listed below](#rules). It is not the game.

`pack.py` does what the game does when a mission loads. It reads the plot `Plot_CTY_Gatecrasher_Plaza`, fills each building slot and road piece with a map the game allows there, and writes one pack file. `viewer` draws that file.

## Use

You need an Apple silicon Mac with macOS 26, Xcode 26, Python 3.10 with NumPy, and a decompressor for the game's packages. The decompressor is not included. Any program works if it repeats this: read a little-endian `u32` packed size, a `u32` raw size and the packed bytes, then write one status byte (1 for success) and the raw bytes.

```sh
python3 pack.py GAME_FOLDER DECOMPRESSOR gatecrasher.pack
sh build.sh
./viewer gatecrasher.pack
sh build.sh test            # checks the battle rules
./viewer gatecrasher.pack --shot picture.png --frames 200   # saves a picture and prints GPU times
./viewer gatecrasher.pack --moment shot --shot picture.png   # also squad, walk, enemy, aim, fallen and broken; --hud yes adds the panels
python3 -m unittest test_rules test_scene test_recipes test_skeletal
```

`GAME_FOLDER` is the folder that holds `cookedpcconsole` and `config`. Packs and pictures contain game art, so keep them to yourself. Git ignores both here.

## Play

Click a tile to move, or a soldier to select one. Blue tiles cost one action and yellow ones two. While the squad is hidden, an enemy would notice a soldier on a red tile. WASD moves the camera, dragging or Q and E turns it, and scrolling zooms.

The buttons along the bottom can be clicked or pressed: 1 aims at the easiest target, and fires when pressed again. 2 is overwatch, 3 reloads, 4 hunkers down, 5 picks a place for the grenade, 6 plants the charge, and Return ends your turn. A button that is greyed out says why when you press it. F or a click picks another target, and Tab the next soldier. While you aim, the panel lists everything that changes your chances, and a click elsewhere only stops aiming. R starts again after a battle.

The panels are this viewer's own design, not the game's (`Screen.swift` and `Hud.swift`).

## Rules

`rules.py` reads the numbers, the enemy groups and the enemy's decision trees from your game's settings files, for Veteran difficulty. `Battle.swift` and `Mind.swift` are new code that follows what the game's scripts do with them. Nothing from the game is in this repository.

- **Hit chance:** aim, range, height, cover, the bonus for a shot nearly along the cover, hunkering and marks. One roll picks a hit, a critical hit, a graze or a miss. As in the game, a struggling squad gets hidden help that the shown odds leave out.
- **Actions:** shots, overwatch, grenades and hunkering end a soldier's turn. Reloading does not. Mobility is in metres, so 12 is eight tiles.
- **Concealment:** the squad starts hidden. It is found out, all at once, when a soldier attacks or stands without cover within eight tiles of an enemy that sees them.
- **Mission:** plant the charge at the foot of the statue and kill every enemy, in either order. Planting needs one action left but does not use it, and it gives the squad away.
- **Destruction:** a grenade breaks every object in its blast that is weak enough, and a missed shot may break the one that it lands on. Damage to objects does not add up, and misses spare the cover that the squad is using. Destroyed objects leave no cover.
- **Will and bleeding out:** soldiers start with a random will. It drops when they first meet an enemy group or are wounded. A soldier who would die may bleed out instead, with a better chance for more will, and lives for four more turns. The squad loses when nobody is left who can act. New rookies cannot panic on this mission in the game, so there is no panic here.
- **Movement:** soldiers walk or climb up to 64 units higher, climb over low walls, and drop down by up to 640 units, each for one step. They climb the map's ladders and drainpipes, one step for each storey up and one step down. A lit strip marks each ladder in reach, and a click on it climbs it. A hidden soldier goes around the red tiles when it can. Falling hurts when the floor is destroyed.
- **Starting places:** the squad starts at one of the map's own starting points. Distance from the statue and some chance pick it.
- **Enemies:** a patrol of three and a guard group of three walk between the corners of their own strips of ground, which lie across the line from the statue to the squad. They come looking when nothing happens for a while or when the squad slips past. The last of a group may run and join another. A group that meets the squad runs for cover at once. Noise and fallen friends draw in groups that have not.
- **Decisions:** `Mind.swift` runs the game's decision trees. They cover jobs, targets, marking, overwatch, and the scores for each place to move to.

What still differs from the game:

- The game's own code for sight, routes, cover angles and patrol routes is compiled and cannot be read as script. This follows its known behaviour, on tiles that are estimated from the map.
- A wall shelters a unit from everyone beyond its line. That reading fits the game's settings for cover angles, but it has not been compared with the game.
- Objects do not burn or explode, and windows break at the first hit that is strong enough. A soldier who falls on somebody lands beside them, and both are hurt. If walls close every side, that soldier still passes through one. Nobody can be carried. The mission has no reinforcements in the game either.
- A grenade needs a clear line to where it lands.
- Enemies never use their grenade, which the game also rules out for this officer on Veteran.

## Soldiers

`skeletal.py` reads the game's skeletal meshes and animations. `figures.py` follows the game's pawn, body part and weapon archetypes to build a rookie, a trooper and an officer. Each part keeps its own rest pose. The pack stores five clips for each soldier, as one bone matrix for each bone and frame: idle, run, fire, fall and climb.

The viewer mixes the two nearest frames, and fades from one clip to the next in 0.15 seconds. The vertex shader then moves each corner with up to four bones. Soldiers walk at the speed of the run clip, 580 units a second, so their feet do not slide. They have their own shadow map, which is drawn again for each frame and fits closely around the soldiers in view.

## Materials

`recipes.py` reduces each of the game's base materials to one of seven families: props, painted layers, alien props, plants, glass, unlit signs and soldiers. `Shaders.metal` has one short function for each family and one lighting function for all. The rules come from the material parameters and switches in the game's packages, and from a study of its compiled shaders. The code is new.

- **Props:** the mask texture holds reflectance, occlusion, tint area and glow area in red, green, blue and alpha. The colour texture's alpha is roughness.
- **Painted layers:** vertex paint and a mask blend two or three full surfaces. Many placed objects have their own paint, and the pack keeps it for each object.
- **Plants:** the mask's blue channel cuts the leaves out, and green lets light through.
- **Glass:** opacity thins the reflection as well as the colour.

`pack.py` prints the number of materials for each base, and every material that lacks something it needs.

## What is approximate

- Standing places, cover and steps are worked out from the drawn meshes by `Field.swift`. They have not been compared with the game's own tile data. Anything low enough can be climbed, while in the game the map says what can. The ladders do come from the map.
- The building and road choices are one fixed, legal set. The game picks them at random.
- Lighting is one sun, one shadow map and a plain sky, not the game's lighting.
- Strength of lights and signs in daylight is one guessed number, `glow_scale` in `Shaders.metal`.
- Sign screens, water, vehicle glow and the sunlight that passes through leaves follow the right inputs with guessed arithmetic. Nothing moves yet.
- Destroyed objects vanish without rubble or debris. Props and buildings turn to rubble where their painted alpha is low, and 16 placed objects use that.
- The mask channels of armour, skin, eyes and hair are read from the textures and parameter names, because no captured shader shows them. The strength of skin highlights and the shading of hair are guesses. Cloth fuzz and light through skin are missing.
- All rookies share one face, one haircut and the default armour colour. Eyelashes and the small changes that the game adds to each face are missing.
- The officer's cape keeps one shape at a guessed angle. In the game it moves as cloth.
- There is no throwing clip, so a grenade is a line and a flash. Soldiers aim level, stand in one pose in and out of cover, and can fall through a wall behind them. Enemies show one tracer for three volleys.
- Doors and other skeletal scenery, decals, light cards and effects are left out.
