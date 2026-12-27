# Real frontend acceptance gate (private, local)
The first meaningful native executable must load the installed XCOM WotC game state, not a fabricated menu.
Exact installed WotC config DefaultGame is XComGame.XComStartupGameInfo; commented alternatives XComShell and XComGame.XComMainMenuGame are not the active default.
DefaultEngine has bSerializeStartupPackagesFromMemory=TRUE, bFullyCompressStartupPackages=TRUE. The configured startup packages are UILibrary_Common, UILibrary_XPACK_Common, UILibrary_PerkIcons, XComEngineMaterials, X2_UnitPalettes, X2NarrativeMoments, XPACK_NarrativeMoments, UEFonts. These exact base filenames do not exist separately in the installed CookedPCConsole; resolve them through startup's exports rather than guessing.
The shipped frontend map named under Engine.PackagesToAlwaysCook is XComShell. UICollection_Shell is seek-free. Physical installed witnesses:
| File | bytes | header profile |
|---|---:|---|
| startup.upk | 19635803 | outer chunk wrapper, 2 MiB block, total raw 89,575,110 (TOC) |
| startup_loc_int.upk | 25872 | outer chunk wrapper, total raw 252,600 (TOC) |
| core.upk | 29928 | outer chunk wrapper |
| engine.upk | 729178 | outer chunk wrapper |
| xcomgame.upk | 9741519 | outer chunk wrapper |
| xcomshell.upk | 85343337 | UE3 845/120 internal package summary |
| uicollection_shell_sf.upk | 977822 | UE3 845/120 internal package summary |
| gfxshellcomponents_sf.upk | 44298 | UE3 845/120 internal package summary |
| 3duibp_shell.upk | 5880 | UE3 845/120 internal package summary |
These are installed/config witnesses, not a complete observed dynamic load closure. Shell variants, XPACK assets, Wwise menu bank, localization, font packages and mods require actual resolution; no character/save data was read. Private existing decoder qualifies Core/Engine/XComGame; startup outer wrapper may exceed previous 60 MiB qualification cap. No compatibility assumptions for equal-length chunks.
Next gates: (1) validate startup + localization outer wrappers with exact decoded bytes and expanded bounded streaming, (2) qualify actual internal shell package layouts, (3) resolve startup class and frontend object's transitive import/serialized ranges (mod precedence included), (4) implement UE3 serialized UObject/property construction, executable UnrealScript interpreter/native class methods and initialization lifecycle, (5) actual GFx UI and input/event bridge with verified Scaleform assets, shell world/material/texture pipeline and production Metal backend, (6) platform services with explicit missing dependencies, (7) load real interactive frontend and verify meaningful menu transitions against installed original. No native menu or gameplay presently demonstrated.
