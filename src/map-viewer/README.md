# Gatecrasher map viewer

Draws the map of XCOM 2's opening mission with Metal 4, straight from your own installed copy of War of the Chosen. It is a test bed for the native port's map loading and drawing. It is not the game: there are no units or rules, only one marker that walks over the map's tiles.

`pack.py` does what the game does when a mission loads. It reads the plot `Plot_CTY_Gatecrasher_Plaza`, fills each building slot and road piece with a map the game allows there, and writes one pack file. `viewer` draws that file.

## Use

You need an Apple silicon Mac with macOS 26, Xcode 26, Python 3.10 with NumPy, and a decompressor for the game's packages. The decompressor is not included. Any program works if it repeats this: read a little-endian `u32` packed size, a `u32` raw size and the packed bytes, then write one status byte (1 for success) and the raw bytes.

```sh
python3 pack.py GAME_FOLDER DECOMPRESSOR gatecrasher.pack
sh build.sh
./viewer gatecrasher.pack
./viewer gatecrasher.pack --shot picture.png --frames 200   # saves a picture and prints GPU times
python3 -m unittest test_scene test_tiles
```

`GAME_FOLDER` is the folder that holds `cookedpcconsole` and `config`. Packs and pictures contain game art, so keep them to yourself. Git ignores both here.

## What is approximate

- Standing places, cover and steps are estimated from the drawn meshes by `tiles.py`. They have not been compared with the game's own tile data. Ladders, climbing and jumping are missing.
- The building and road choices are one fixed, legal set. The game picks them at random.
- Lighting is one sun, one shadow map and a plain sky, not the game's lighting.
- Material rules are worked out from the textures, not copied from the game's shaders. Roughness, reflectance, occlusion, tint and glow channels look right but are not confirmed.
- Blended ground materials show only their main layer.
- Doors and other skeletal meshes, decals, light cards and effects are left out.
