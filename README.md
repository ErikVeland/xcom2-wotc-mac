# XCOM 2: War of the Chosen on Apple silicon

Research into making the Mac version of XCOM 2: War of the Chosen load and run well on Apple silicon, with a full set of mods. Feral's Mac release (1.3.2) is Intel-only, so today it runs through Rosetta.

There are two tracks:

- **Intel game:** find out where the existing game spends its time, and speed it up without changing game files.
- **Native port:** early research into a native ARM64 and Metal version.

This is a personal project. It is not affiliated with or endorsed by Firaxis, 2K, Feral Interactive or Epic Games.

## Status, 27 December 2026

There is nothing here to install yet. Everything is tested on one machine, an M4 Pro Mac mini with 221 mods at 3440×1440, using isolated copies of the game and a save.

| Work | State |
| --- | --- |
| Feral's unused Metal renderer | Runs the menu at about 78 fps and missions at about 30 fps, by the tester's reading of the on-screen counter. The add-on works around one shader that Metal rejects |
| Load-time add-on (`intel/accel`) | Menu in about 67 seconds, down from about 119. Loading screen for a late-game save in 31 to 33 seconds, down from 37. One tester, runs not matched |
| Earlier Intel patches | The resource request patch is in every current build. Two more fixes are now in the add-on, not yet run there |
| Stutter | The engine waits for the graphics chip every frame, which takes 62% or more of the render thread's time in missions. A first fix only moved the wait. A second is built but not yet run in the game. Garbage collection also stops play for 0.1 to 0.2 seconds every 15 seconds |
| Native port | Reads game packages and renders some original meshes and materials. Not playable |

[Intel findings](docs/intel-findings.md) has the evidence, including what did not work.

The build the tester plays on is `intel/launchers/0 - Play.command`. It keeps one lasting copy with its own saves, and uses only add-on parts that have finished missions without a crash.

## Layout

- `intel/`: trials, launchers and the load-time add-on for the Intel game.
- `src/`, `tests/`, `tools/`: native port research and the first Intel patch tools.
- `docs/`: findings and design notes. Start with [Intel findings](docs/intel-findings.md), [Feral's Metal renderer](docs/feral-metal.md), [lessons for the port](docs/port-lessons.md), [native port](docs/native-port.md) and [Metal renderer](docs/metal4-renderer.md).

The trial scripts expect the author's folder layout and exact game version, so they will not run elsewhere without changes.

## Ground rules

- The repository contains no game executables, assets, saves, SDK files or credentials. You need your own copy of the game.
- Nothing modifies the installed game or original saves. Experiments run in isolated copies and check file hashes before and after.
- Results state what was measured, on which build, and what is still a guess.

## Build and test

```sh
pip install ziglang
python3 intel/accel/build.py build/accel     # builds the add-on and its test program for Intel macOS
python3 -m unittest tests/test_feral_metal_inventory.py
cd intel && python3 -m unittest test_pref_trial
```

`build.py` downloads mimalloc 2.2.4 (MIT) and checks it against a pinned hash.

## Licence

[MIT](LICENSE), for the code in this repository only.
