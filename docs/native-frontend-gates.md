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

## Qualified physical metadata (13:08 Brisbane, 27 Dec 2026)
The outer wrapper now has an explicit separate codec identity, 256 MiB logical cap,
2 MiB blocks, exact descriptor/physical EOF validation, and a 16 MiB maximum read.
The internal reader projects only metadata: the descriptor insertion is exactly
16 bytes per chunk, and first logical compressed byte equals the name-table
offset. This removes the inserted descriptor bytes solely for parsing table
offsets; canonical logical reads still refuse the unqualified summary prefix.
ARM64 and Rosetta tests independently match Python name/import/export parsing,
package-root identities, selected class export identities, and SHA-256 of
the header. No protected bytes retained. External reference codec is private,
not product-linked; both native builds share it, not two independent codecs.

| Actual package | Names | Imports | Exports |
|---|---:|---:|---:|
| Core | 866 | 18 | 1615 |
| Engine | 18678 | 170 | 28384 |
| XComGame | 86732 | 2377 | 168834 |
| Startup | 14397 | 94 | 8571 |
| Startup_LOC_INT | 53 | 6 | 10 |
| XComShell | 5518 | 437 | 14078 |
| UICollection_Shell_SF | 205 | 15 | 181 |
| GFxShellComponents_SF | 38 | 7 | 5 |
| 3DUIBP_Shell | 187 | 32 | 20 |
| XPACK_Shell_Chosen | 4602 | 455 | 18301 |
| XPACK_Shell_Intro | 4121 | 423 | 9976 |

Full Startup wrapper streamed independently: 43 blocks, 89,575,110 decoded
bytes SHA256 c8816470c5ed6d1d7093bbc9ffc903247c980481907be6cf275f6b0e7ef41806.
Startup_LOC_INT: one block, 252,600 bytes SHA256
2f34091c925979e5ee880a08ad13e9cb9660d61f5af3ed1a898cf961c2aad0b9.
No equal extent candidate. Both strict reference metadata profiles passed.
All eight configured startup package roots verified in merged Startup (seven)
and Startup_LOC_INT (UEFonts). Actual XComGame class exports UIShell,
XComMainMenuGame and XComStartupGameInfo confirmed. They are serialized class
objects, not runnable methods; their bytecode and native bindings remain open.

Actual direct import-root candidates include Core/Engine/XComGame, GFxUI,
GameFramework, IpDrv, OnlineSubsystemSteamworks; all seven have matching
standalone packages. UICollection_Shell imports gfxComponents,
gfxGamepadIcons, gfxXComIcons; gfxComponents/gfxXComIcons have matching _sf
files; gfxGamepadIcons has no exact standalone candidate. The physical shell
imports EngineDebugMaterials, EngineMaterials, EngineResources, UI_3D and
XComEngineMaterials with no exact standalone candidate and several effects
(e.g. FX_Gremlin, FX_Psi_Loot) that have seek-free package candidates.
Do not guess root aliases from case-folded filename matches: resolve package
exports and exact import identities, detect ambiguity and mod precedence.
Root-name lists and header hashes for all 11 packages are in scratch
frontend-arm64.log and frontend-x86_64.log, byte-identical by cmp.

## Two-wave direct/transitive package candidate audit
A bounded two-wave expansion from the eleven seed packages verified 37 actual
installed native metadata headers on both architectures (byte-identical
closure-arm64.log and closure-x86_64.log). One candidate,
soundbinks_x2032_darkvolunteerpart2_sf, failed the strict profile and remains
unqualified; no codec or layout inferred. Further roots introduced by wave two
are not represented as a completed closure. Both architectures match independent
Python exact package-root exports (root-level Package class, instance zero),
class superclass identities, and number of immediate export children.

Actual class graph in XComGame:
- XComStartupGameInfo -> XComGameInfo (2 direct export children)
- XComMainMenuGame -> XComMainMenuGameInfoNativeBase (2)
- UIShell -> UIScreen (56)

The explicit NativeBase superclass is strong evidence of the need for native
runtime implementations, not simply UnrealScript bytecode plus a renderer.
Some root identities have multiple physical candidates: UILibrary_Common and
UILibrary_XPACK_Common both in Startup and XComGame; EngineMaterials in Engine,
Startup, and XComGame; several FX roots in many seek-free packages. Exact object
identity and actual load precedence must be resolved before choosing a candidate.
UEFonts and EngineFonts are verified package exports in Startup_LOC_INT.
EngineResources is in Engine; gfxGamepadIcons and gfxComponents in XComGame
(the latter also has an installed seek-free filename candidate).
Zel_RAD has neither a qualified package export nor an exact installed name
candidate, so remains a concrete unresolved root. A matching root-export
name does not prove every required child export is present, or that an owner
wins precedence; a matching standalone filename is weaker still.
The full private root/candidate audit remains in Games scratch, not in the
source repository. No game content saved, no game execution.

## Actual serialized frontend fields
Native ARM64 and Rosetta field chains independently matched Python
wrapper/metadata/serialized-record oracles for eight actual XComGame classes:
XComStartupGameInfo, XComMainMenuGame, XComMainMenuGameInfoNativeBase,
XComGameInfo, XComShell, UIShell, UIScreen and UIPanel. The direct and nested
function/state field chains cover 643 actual field exports, including 201
functions, four states and property declarations/parameters. 24,743 actual
serialized script bytes were bounded but not interpreted, disassembled,
written, or executed. Every payload hash, object/sibling/child reference,
metadata superclass, function structure extent, state function-map extent,
and nested UField list matches the independent parser, with identical ordered
witness SHA256 32c06fcc155a6c0e3f26c20905bfc9beac899e5c25c93d728a996fd9001145c3.
The observed profile accepts only None-tagged field preambles, matching
owner/child/super revisions, null script text/cpp text, exact 15-byte function
tails and bounded state maps. Unsupported variants fail closed. Class-specific
tail data and property-specific type bodies remain opaque. Actual script
bytecode memory vs serialized sizes differ: Startup InitGame 31/19 bytes;
PendingMatch 37/37 bytes. These are evidence of serialization only, not a VM.
Reference discussion used the local pinned MIT UELib source as a format
reference; no third-party source was copied or linked into the reader.
Next: qualify class-tail defaults, property metadata/type-specific bodies,
exact import paths, then instruction-level bytecode semantics and native
runtime binding. Real frontend rendering/state execution remains unverified.

## Exact physical-owner candidate paths
The standalone alias table is explicitly limited to seven known runtime
package names with qualified matching files. A merged root is accepted only
as a top-level exported object whose class reference is a direct Core.Package
class import (Core.Class signature). Import paths preserve exact name bytes
and instance numbers; traversal is through positive exported children only.
No filename suffix inference, case-normalization, package override winner or
mod ordering is claimed.

ARM64 and Rosetta matched independent Python exact physical-owner/path/class
candidate vectors for all 7,508 import entries across the 37 qualified
packages. Identical ordered SHA256:
62091c914ec707547a8728d876570fc25314c8aa1a8093320dba5197305f64e8.
- 4,864 imports have candidate paths: 3,214 have one exact-class physical
  candidate; 74 have competing physical paths; 1,576 have only unverified-class
  candidates (not resolved).
- 227 have no exact child path; 185 are package root declarations.
- All 2,232 structurally unsupported import chains have a positive export
  as outer, not a negative import-only path. This is a concrete next
  serialization/linker profile requirement, not missing assets by inference.
- XComShell specifically has 219 candidate paths (38 unique exact-class,
  13 competing, 168 unverified-class), 7 no-path imports, 15 root declarations
  and 196 positive-export-outer paths.

Both native architectures pass the synthetic merged-package/competing-owner,
missing-path, and unsupported outer fixture. Retain all candidates and
unsupported outcomes; even a unique exact-class result does not assert actual
engine ownership until the mod-aware runtime import precedence is verified.
No actual menu has been executed or constructed.

## Real class default objects and observed typed tags
Each of the eight actual frontend serialized class records ends in a positive
default-object reference, matching the exact Default__ClassName export,
top-level outer and ClassIndex of the class. Native ARM64 and Rosetta both
match independent Python exact default records, tag name/instance/type, index,
payload offset/extent, terminal None and complete payload SHA256.
54 tags: 15 Bool, 11 Object, 12 String, 9 Float, 2 Int, 3 Name, 2 enum Byte.
All eight records consumed exactly to EOF with no opaque/trailing record bytes.
Both architecture ordered witness hash:
71d1b65a114b6b7faf135109684c1907d3c64b7b3fa56ad9d824495ae9c7f3b4.
Strict scalar size, exact FName/object references, bool inline encoding,
enum-name and enum-value FName, bounded FString extent/terminal NUL.
Complex/unobserved tags (arrays/structs) refused. No actual default values
were printed or written to disk; only tag metadata and payload hashes. Seven
synthetic rejection tests and default-reference/valid-tag fixture passed on
both architectures. This is a bounded real object-state input profile, not
object construction, property inheritance/config overrides, script VM,
native methods or graphics/UI implementation. Those remain needed.

## First actual startup instruction envelopes
The four real script records XComStartupGameInfo::InitGame/PendingMatch
and XComMainMenuGame::InitGame/PendingMatch pass a strictly bounded native
instruction-envelope parser and independent Python parser on both architectures.
Each InitGame is 19 serialized / 31 memory bytes, 7 tokens, 3 validated object
references (including a genuine out-variable field); each PendingMatch is
37/37 bytes, 5 tokens, one validated name ref and one label. Both actual state
label tables begin after opcode at memory 11, state header offset 12; label
target zero is a verified instruction boundary before the table, sentinel
65535 and terminal EndOfScript are exact. Aggregate 112 serialized /
136 memory bytes, 24 tokens, 6 object references, 2 name references, 2 labels,
zero direct native calls in these four envelopes. Byte-identical ordered
independent witness SHA256:
11e037fda783966859ba74f52fc3a1f7563cfb4ca18e55b3cd05e18a4aa51266.
Both architecture 6 malformed instruction fixtures pass (including refusal of
unsupported native opcodes and labels targeting table data). These are static
instruction boundaries, reference and call-expression nesting checks only;
neither expressions nor dispatch were executed. The larger 201-function
frontend method corpus has not been opcode-qualified. No virtual call
resolution, native binding, call frames, state transition runtime, or genuine
menu UI execution. Next gate: qualify called superclass/methods and build
bounded VM semantics plus real UObject state transitions, preserving native
service boundaries rather than substituting a menu mock.

## Mixed positive-export outer candidate profile
Native resolver has an explicit opt-in profile for the previously refused
positive-export outer chains: the local serialized positive chain must reach
a verified top-level Core.Package export, preserving names and instance
numbers. No negative continuation, unqualified root, cycle, or excessive
depth is accepted. The physical local outer is evidence of the logical
namespace, not evidence of proprietary engine import precedence.

All 2,232 previously unsupported actual imports in the 37 qualified package
set meet this structural namespace profile. 1,385 acquire candidate paths
(15 competing) while 847 lack exact child paths. All 7,508 imports: 6,249
candidate paths (4,403 unique exact-class, 89 competing, 1,757 unverified
class-only), 1,074 no-path, 185 root declarations; no structurally unsupported
outer chains. Independent Python vs ARM64 and Rosetta identical complete
ordered candidate SHA256 2429a8f0c2ff89d1d811b0aa029622a2886cd32d17c26ee56abcbcf481bc3eb4.
The synthetic fixture distinguishes qualified positive package root, another
unproven positive export outer that must still be refused, and two competing
physical package owners. No selected winners or real linker behavior claimed.

## Actual startup VM call execution and hard blockers
The native binding profile accepts exact Core/Engine/XComGame standalone
package aliases, imported class/function/state signatures and exact positive
export paths. A null ClassIndex is admitted as Core.Class only after its
actual serialized class header and class-default reference validate.
Ambiguity, unsupported signatures and missing inheritance fail closed.

Both architectures, independently cross-checked against Python physical
wrapper and exact member/superclass lookup:
- XComStartupGameInfo.InitGame and XComMainMenuGame.InitGame both genuinely
  forward Options (value) and ErrorMessage (out reference) to
  XComGameInfo.InitGame via FinalFunction. That genuine script in turn executes
  the exact superclass call to Engine.GameInfo.InitGame.
- Actual Engine.InitGame local declarations comprise the two string parameters,
  two string locals, one int, one class and two object locals. Their observed
  flag prefixes distinguish parameters from locals. The non-string locals
  are not constructed or initialized by this VM. It enters Engine.InitGame
  and stops at unimplemented Let (0x0f), stored offset zero.
- Both actual PendingMatch states begin at their genuine Begin label, dispatch
  virtual StartMatch to Engine.GameInfo.PendingMatch.StartMatch through the
  actual state-superclass relation, and enter it. This fails closed at
  JumpIfNot (0x07), stored offset zero, not a fabricated successful transition.
- No complete actual method or state is claimed. ErrorMessage external slot
  is unchanged on blockers; no actual state stop is claimed. Transactional
  frames implement only typed string value/out forwarding, exact final/virtual
  dispatch, void return and state Stop. No invented native adapters.
- Both architectures pass original synthetic fixture execution to genuine
  final/virtual return and Stop semantics, plus unsupported opcode,
  wrong-owner and direction refusal.

Identical actual VM trace SHA256
2a81a1e22ed7829cbd90ae4153d6355af3623d4af3bb35791207be64e1e69465.
Next: real property/object initialization and Let/JumpIfNot and requisite
expression semantics in the actual Engine methods. Proprietary native
services remain explicitly unimplemented. No game process or visual menu.

## Real Engine expression dependencies (no invented instance values)
The actual Engine.GameInfo.InitGame first Let expression consumes 46 stored
bytes and targets Engine.GameInfo.MaxPlayers. Its nested virtual declaration
is exact Engine.GameInfo.GetIntOption, taking two string inputs and one int
input, returning int. The native opcode is actual Core.Object.Clamp index
251. Its actual serialized declaration has Native flag, three integer inputs
and one integer return; the other exact instance operand is
Engine.GameInfo.MaxPlayersAllowed. No Clamp implementation is installed and
no instance field value is guessed. The VM validates the actual expression
references, exact function/native declaration and formal direction/type,
then stops with unconstructed instance values and unimplemented native
Clamp, before any instance write.

Actual Engine.GameInfo.PendingMatch.StartMatch's first conditional operand is
a BoolVariable wrapping the exact Engine.GameInfo.bUsingArbitration field
with conditional memory target 26. The frame does not construct a game
instance or guess the boolean, so this branch stops before a state change.
These exact operand identities and declaration signatures are independently
verified from physical source bytes by Python and match ARM64/Rosetta VM
trace exactly: d22c677d9a602587f6d9d201419fee7c5d296478a1069cc9fbc16dc26f347495.

The limited VM executes local string assignments and true out-reference
propagation on an original fixture, and rolls back the mutated private
out value when the subsequent opcode is unsupported. Actual startup still
blocks, retaining untouched external out value and no accepted state.
Next real work is inherited class default construction for typed instance
properties, configuration/native runtime initialization semantics, qualified
GetIntOption/Clamp implementation and full branch target mapping. Pure
mathematical Clamp behavior alone is not sufficient to construct an actual
Engine state; no real menu is claimed.

## Inherited startup baseline and option semantics inspection
During the controlled Intel A/B and concurrent Duo build, no new compilation,
game launch, foreground action or profiling was performed. Reproducible
inspection-only tool tools/inspect_startup_inherited.py reads bounded local
wrapper blocks and the installed/copy-only configuration evidence.

Both actual startup class chains extend Core.Object -> Engine.Actor ->
Engine.Info -> Engine.GameInfo -> XComGame.XComGameInfo; Startup ends in
XComStartupGameInfo, MainMenu adds XComMainMenuGameInfoNativeBase then
XComMainMenuGame. All eight distinct CDO envelopes terminate exactly,
69 tags total, including bounded opaque array and struct envelopes. The three
specific property declarations and serialized contents:
- MaxPlayers: Engine.GameInfo IntProperty, flags 0x44000, declared value 16
  at CDO tag byte 272; no subclass override.
- MaxPlayersAllowed: Engine.GameInfo IntProperty, flags 0, declared value
  32 at CDO tag byte 300; no subclass override.
- bUsingArbitration: Engine.GameInfo BoolProperty, flags 0, absent from all
  eight serialized CDOs. Absence is not interpreted as the value of a real
  constructed/configured runtime instance.

Installed BaseGame.ini sets Engine.GameInfo.MaxPlayers=16; installed
DefaultGame.ini explicitly BasedOn that file and sets
DefaultGame=XComGame.XComStartupGameInfo. The isolated generated XComGame.ini
copy has those same values. Actual source config digests are retained in
scratch inherited-inspection.log, not a claim about runtime config precedence.
No active user configuration or saves read.

Actual option-method envelopes have exact serialized and expanded-memory
extents, with all 11 branch targets on observed token boundaries:
| Method | Serialized | Memory | Branches |
|---|---:|---:|---:|
| GetIntOption | 59 | 87 | 1 |
| ParseOption | 82 | 118 | 3 |
| GrabOption | 162 | 222 | 5 |
| GetKeyValue | 100 | 140 | 2 |
Native index identities are independently resolved in actual Core.Object:
122 EqualEqual_StrStr, 123 NotEqual_StrStr, 124 ComplementEqual_StrStr,
126 InStr, 127 Mid, 128 Left, 146 Add_IntInt, 153 GreaterEqual_IntInt,
251 Clamp. GetIntOption contains primitive cast 0x4a. Original installed
Mach-O static symbol table scan did not expose these Core native wrapper
symbols or a native registration table symbol. Their declarations are proven,
but the native implementations and exact edge behavior are not thereby proven.

Design gates:
1. Recreate only the declared inherited default baseline, preserve provenance
   and opaque/unserialized fields; don't treat as a constructed game object.
2. Parse exact option method token trees, stored/memory positions and legal
   statement branch destinations; no execution of an incomplete profile.
3. Bind actual virtual method signatures and real function argument aliases.
4. For native primitives, require independently verified semantics or a
   clearly distinguished candidate reference model, with bounded valid input
   domain; fail closed on unsupported/ambiguous cases. No fabricated native
   result. Primitive declaration identity and mathematical names alone do
   not prove original native runtime behavior.
5. Genuine instance construction/config application and state initialization
   remain prerequisites to executing the real arbitration conditional.

The option branch-target audit is stronger than generic token bounds: all 11
actual destinations match top-level statement starts. Typed formal metadata
was independently read, including GrabOption Options/Result out strings,
GetKeyValue Key/Value out strings, and typed return slots. Every actual InStr
call includes three EmptyParm optional slots (bSearchFromRight, bIgnoreCase,
StartPos), every Mid call includes one EmptyParm optional Count. Actual Core
native declaration stubs contain only Nothing placeholders followed by
NativeParm object references, not the default values or native implementations.
InStr 30/50 stored/memory, Mid 18/30, Clamp 17/29. Thus optional default
behavior cannot honestly be recovered from these package declarations alone.
This narrows the original-native verification scope. No assumptions about
case behavior, default search position, omitted substring count or arithmetic
edge semantics were installed as verified native implementations.

## Native declared inherited baseline and actual option AST/VM checkpoint
After both Intel comparison runs were confirmed normally exited, sequential
low-priority native ARM64 and translated x86_64 tests were run with no XCOM
process, no gameplay launch and no heavy profiles.

Original C++ inherited baseline reader now matches independent Python for the
two real class chains. All CDO tag envelopes consumed to exact terminal;
only Array/Struct contents remain explicitly opaque. Scalar field identities
resolve uniquely through the actual superclass chain. The explicit 16/32
CDO values and matching installed/generated config witnesses are proven.
bUsingArbitration remains unknown and no actual object construction/config
precedence is claimed.

Original native option instruction-tree decoder verifies all four actual
Engine methods, exact 403 stored / 567 expanded memory bytes, all 11
top-level branch destinations, actual method/native call identities, and
literal/optional argument counts. All nine native declarations have exact
index and actual function flags/formal type/direction; no native behavior
is installed. The typed VM executes actual GetIntOption -> ParseOption ->
GrabOption on two explicit fixture inputs (empty and a MaxPlayers option).
Both consistently stop before the first unverified native operation:
Core.Object.Left, index 128, neither omitted nor guessed arguments.
No accepted return value or input mutation is produced. ARM64 and Rosetta
match the independent inspection receipt and exact physical-byte oracle,
ordered witness SHA256 e057ecbcd5a32b6322688c02c09b52d7c520173393558c35bcb3b3e00c6fd83b.

Both architectures also complete original synthetic typed true/false branches,
integer return, out-string assignment/commit and rollback after a deliberately
unimplemented native call. Refuse nested branch targets, malformed CDO
terminal, duplicate selected config and config/CDO disagreement. This is
real interpreter behavior in the bounded domain, not a simulated menu.
The actual original native implementation bodies/optional defaults remain
unqualified, and actual GameInfo instance construction and arbitration state
must not be invented.

### Installed native dispatch and arithmetic qualification

The installed x86_64 executable revision SHA256
850bd43e4cc3b6ef88ecde7ab7e2d80e87023bf3485d8beedad97a65654f9ef3
has 122,507 LC_FUNCTION_STARTS entries. The read-only inspector verifies
nine Core.Object native declarations against unique name/member-pointer
registration rows and independently locates exact initializer instructions
that copy the same 16-byte member pointer into the numeric dispatch slots.
No symbol-name heuristic is needed for these nine matches. It refuses
any other executable revision. The primary numeric dispatch base is
0x1035f7d40; the independent primitive-cast base is 0x103607d50.
The 12 verified slot identities comprise those nine native declarations,
the two VM opcodes and one cast:

- opcode 74 (EmptyParm), routine 0x100b71990, length 48. Disassembly
  shows frame flag bit 2 set and three frame reference slots cleared;
  no result pointer write. This supports omission preserving the initialized
  parameter value, but is not a complete FFrame implementation.
- opcode 56 (PrimitiveCast), routine 0x100b756a0, length 64. The next
  byte selects a member pointer from the independent cast table.
- cast 0x4a, routine 0x100b76c00, length 240. String-to-int wrapper
  calls helper 0x101602770. Helper semantics are not yet qualified.
- native 146 (+), 153 (>=), 251 (Clamp): independently interpreted
  installed x86 result-producing tails and original C++20 implementations
  match all 33,993 cases per architecture (ARM64 and Rosetta x86_64).
  Cases include int32 overflow/wrap, extreme signed comparisons and inverted
  Clamp bounds. Clamp prioritizes the lower bound when value < lower,
  even for inverted bounds; otherwise the upper bound is applied.
  The frame parameter slots were verified via preceding indirect dispatch
  calls to argument evaluators. These are arithmetic return semantics only,
  not a native wrapper/FFrame execution claim. The model is not yet connected
  to the startup VM, deliberately preserving its fail-closed behavior.

Observed native optional defaults: InStr has initially false/false/-1
for the last three arguments; Mid has initially INT_MAX for omitted count.
These are wrapper initialization literals, not qualification of full string
helper behavior. The next actual VM gate remains Core.Object.Left followed
by FString storage/comparison/substrings, optional-parameter dispatch and
string-to-int conversion. The original executable is read only; no game
process was launched; no routine bytes or assets are saved in this repository.
This is not a main-menu or game execution claim.

Reproduce from local installed executable, existing private declaration receipt,
and independently compiled ARM64/x86_64 probes with tools/inspect_native_registry.py
and tools/qualify_integer_primitives.py. The private receipts are not committed.

### Actual option scripts and first two InitGame assignments

Pinned installed-revision evidence expands the previous native slot witness
to 16 string helper/control-flow ranges. The ASCII-only bounded original
implementations are checked against independent control-flow expansion with
18,000 fixture cases per target architecture. These are control-flow models
grounded in the exact installed revision, not a claim of native x86 execution.
The native string domain deliberately refuses non-printable/Unicode input,
embedded NUL, unknown optional argument combinations and nondecimal casts.

- Left: signed requested-count clamp, FString length includes terminator
  when nonempty, construction helper allocates count+1 and copies 16-bit
  code units with a terminator.
- Mid: unsigned start and wrapped end, clip to actual string length,
  and omitted count initialized to INT32_MAX.
- InStr: optional args false/false/-1, ordinary forward case-sensitive
  UTF-16 unit search. An empty source returns -1 even for an empty needle.
- Eq/NotEq: native UTF-16 code unit comparison; Eq has a distinct
  FFrame function-name branch. The installed hardcoded name initializer
  at 0x100126834 identifies FName 0x232d as DoImportCharacter; ordinary
  Eq is admitted only for the actual GrabOption method.
- ComplementEq uses the installed tolower stub; admitted printable ASCII
  only. Cast uses the native CFStringGetIntValue path with sscanf %X
  fallback; admitted only signed int32 decimal input within range.
- Add, GreaterEqual and Clamp reuse the previously differential-qualified
  arithmetic model.

Actual installed serialized Engine.GameInfo.GetIntOption, ParseOption,
GrabOption and GetKeyValue execute to returns 16 (empty input) and 24
(explicit ?MaxPlayers=24) with the proven native semantics. Actual class
bindings, package hashes, CDO envelopes and prior AST evidence are checked
on each qualification run. No synthetic startup script is substituted.

The real XComStartupGameInfo.InitGame and XComMainMenuGame.InitGame
superclass paths subsequently execute the first two genuine Engine.GameInfo
InitGame assignments in a declared-only CDO/config fixture:

- MaxPlayers = 16 or 24, limit 32.
- MaxSpectators = 2, limit 32. Independent CDO witness offsets 216 and 244;
  installed BaseGame.ini and isolated generated config agree on 2,
  no other spectator override admitted.
- Next genuine gate: Engine.GameInfo.GameDifficulty at stored offset 101,
  whose different field type is not yet qualified.

Both architectures produce byte-identical traces, witness SHA256
f6446ccd33aaefb2eea38794b2fbc1e720846d332192dc7115bbcacce10a5558.
Both InitGame transactions fail closed at the next unknown field and leave
external out parameters unchanged. The provisional declared field
assignments do not become a live UObject instance. PendingMatch's
unconstructed arbitration state remains unresolved. Nothing is rendered,
and the actual main menu is **not yet operational**.

Reproduction: run inspect_native_registry.py and qualify_option_primitives.py
against the installed executable and independently compiled probes; use
qualify_startup_profile.py with the optional sixth installed-executable
argument to opt into the pinned witness mode. Omitting it preserves the
previous strict unimplemented-native boundary. The probe test output is
asserted against exact expected methods, values, both class paths, the
spectator-tag witness and the next actual unresolved field. No proprietary
routine bytes, original package copies or private config data are committed.

### Real GameDifficulty and GameSpeed branch; TimeLimit construction gate

The third serialized Engine.GameInfo.InitGame assignment is a FloatProperty
rather than an enum or byte. Independent installed CDO inspection verifies
GameDifficulty = 1.0 at tag offset 104, property flags 0x44000; installed
BaseGame.ini and copied generated config both agree on +1.0.
The actual expression is FMax(0.0, float(GetIntOption(Options,
"Difficulty", int(GameDifficulty)))). The installed binary yields
unique numeric initializer member-pointer bindings:

- native FMax (245), 0x100b59120; finite B <= A ? A : B SSE result
  selection, including first-operand selection at signed-zero ties.
- cast 0x3f, 0x100b75aa0; integer-to-float conversion.
- cast 0x44, 0x100b75ea0; truncating float-to-integer conversion.
- native Max (250), 0x100b5b350; signed integer maximum result tail.

Pinned binary hashes and four inspected tails are checked on every
qualify_float_primitives.py run. Independent finite-domain models match
original C++ implementation in 15,000 cases each ARM64/x86_64, including
signed zero. Unqualified rounding (integer magnitude beyond 2^24),
nonfinite and overflowing casts are refused, not estimated.

Actual startup traces for both real startup class chains advance through
MaxPlayers, MaxSpectators and GameDifficulty; empty fixture gives
16/2/1.0, explicit ?MaxPlayers=24?Difficulty=3 gives 24/2/3.0.
The next actual local assignment invokes ParseOption("GameSpeed") via
the validated option script. Both fixtures execute the actual non-equality
condition and skip the real Engine.GameInfo.SetGameSpeed call at proven
memory branch target 265, verifying the entire skipped instruction extent.
Nonempty GameSpeed is intentionally refused because world/time-dilation
effects are not qualified.

The next exact executable gate is Engine.GameInfo.TimeLimit via native Max
(250) and GetIntOption. Its IntProperty flags are 0x4000, but no explicit
TimeLimit tag exists in any inherited CDO, and no matching installed or
generated config value exists. Independent Python inspection and the
native CDO/config test both confirm absence. Do not equate an absent
serialized scalar tag with a constructed instance's zero value: actual
UObject construction/default propagation is unqualified. This gate stops
before the next genuine Actor.Spawn(BroadcastHandlerClass, ...) expression.
The subsequent object construction/native execution chain remains to be
implemented; no shell/menu is rendered.

Both architectures produce identical, strictly asserted trace SHA256
193e9d1c81c1ca70dc81fa4d800069b716da2a1990eeed47af850b9afb0762a0.
Transactional option VM synthetic regression tests pass on each. The
declared fixture assignments do not mutate external out values or
construct live UObject instances. Installed game files remain read-only.

### Constructor-backed TimeLimit and genuine Spawn world-state gate

The installed executable's dyld export trie contains full routine symbols
not present in ordinary nlist output. Independent bounded trie traversal
verifies 14 exact symbols and 16 pinned instruction ranges, including:
UObject::StaticAllocateObject (0x10014cd70),
StaticConstructObject (0x100128360), InitProperties (0x100138610),
UClass::GetDefaultObject (0x1011d3300), native GameInfo-family constructors,
AActor::execSpawn (0x100fff1f0), UWorld::SpawnActor (0x1000677e0),
and the actual _GWorld variable (0x1035f2d20).

For the ordinary class-default construction path, StaticAllocateObject
zeroes the complete class-sized object buffer via imported ___bzero.
Its CDO branch selects the parent class/archetype size; InitProperties
copies parent/default bytes from offset 0x60 for the supplied default
extent via imported _memcpy. Both import identities are independently
resolved from the indirect-symbol table. UClass::GetDefaultObject
recursively obtains the superclass object and passes that archetype into
StaticConstructObject. The native class registration size literals are
AInfo 0x288 and AGameInfo 0x4d0. The actual replication routine binds
the UTF-16 name TimeLimit and compares its native word at offset 0x2a4
on both objects. Engine.Info has no serialized own properties (independent
package inspection). The new GameInfo TimeLimit word lies outside the
AInfo copied prefix and inside its own zero-filled allocation. The pinned
UObject base constructor, AGameInfo, AXComGameInfo and
AXComMainMenuGameInfoNativeBase constructor bodies do not write that word;
the intrinsic property-values initialization routine is empty. All actual
inherited CDO and selected config layers omit TimeLimit. Thus the
ordinary constructed-default fixture admits TimeLimit=0, separately
from declared scalar tags. Arbitrary live actors, alternate archetypes,
unknown native callbacks and runtime state are not qualified.

Both real startup class chains now execute the actual
Max(0,GetIntOption(...,"TimeLimit",TimeLimit)) assignment, yielding 0
for the empty fixture and 15 for the explicit
?MaxPlayers=24?Difficulty=3?TimeLimit=15 fixture. The native Max result
tail and declaration are independently pinned. The fixture is opt-in
and requires the constructor evidence tool; failure does not invent
a live UObject or commit external out values.

The immediate real next assignment is stored bytes 245..269 of installed
Engine.GameInfo.InitGame (1633 stored / 2281 memory bytes, script hash
b7158b5a6e4f6891c43e88bb9b6f3058a81e432be270669540c94b9e937b7e4f):
BroadcastHandler = Spawn(BroadcastHandlerClass, seven omitted args).
Independent CDO inspection resolves BroadcastHandlerClass to
Engine.BroadcastHandler at inherited tag offset 508; destination
ObjectProperty and source ClassProperty constrain the same real class.
The actual class ancestry is Engine.BroadcastHandler -> Engine.Info ->
Engine.Actor -> Core.Object. Native Spawn has index zero (name-bound);
all eight parameter and ReturnValue metadata records are checked.
Its installed wrapper dereferences real _GWorld and directly invokes
UWorld::SpawnActor. No null, synthetic or provisional actor is returned.
The first remaining runtime gate is the actual GWorld/UWorld construction,
world-owned level/actor setup and real SpawnActor behavior. This is not a
completed InitGame, actual live menu, or graphical demonstration.

Strict ARM64 and Rosetta runs match exactly: witness SHA256
d4309f753e99a24e2a30727597fe0e0488311bb00c87a5e549187a531210858e.
The inspect_startup_inherited.py optional additional field arguments
GameDifficulty TimeLimit MaxSpectators MaxSpectatorsAllowed
BroadcastHandlerClass BroadcastHandler reproduce the independent CDO and
first Spawn operand witness. All installed files remain read-only; no
original executable or proprietary code bytes are saved here.

### Actual startup map world roots and first native world initialization gate

The installed BaseEngine.ini URL Map/LocalMap is Entry/Entry. Installed
DefaultEngine.ini overrides this to XComShell/XComShell; the isolated
generated XComEngine.ini selects XComShell/XPACK_Shell_Intro. These three
config identities and exact values are independently hash-checked, not a
live runtime map-selection observation. Both installed candidate maps
are qualified using their pinned full-file SHA256, exact 845/120 metadata,
strict internal flag-8 block decoder and bounded logical reader.

The original native map reader resolves only unique class-checked roots
and validates the actual serialized native reference prefixes:

- XComShell: TheWorld export 12938 (Engine.World), PersistentLevel 4014
  (Engine.Level), WorldInfo#1 12939 (Engine.WorldInfo).
  World payload 4976 bytes, Level 25436, WorldInfo 342.
  Level roster 214 slots, 212 distinct positive actor exports all owned
  by the actual PersistentLevel, two null slots. Actor index 0 is the
  actual WorldInfo, index 1 is null.
- XPACK_Shell_Intro: corresponding exact exports 8981, 2844, 8982.
  World payload 140 bytes, Level 54369, WorldInfo 342. Level roster 236
  slots, 233 distinct positive actor exports all owned by the real
  PersistentLevel, three null slots; WorldInfo at index 0 and null index 1.

For both maps the native serialized World reference is at stored offset 12;
it matches the actual owned PersistentLevel. Level's first native
reference matches its own export and the following count and complete
ordered actor references are checked. The WorldInfo 26-byte state-frame
prefix is retained opaque (not executed), followed by the actual six
tagged properties: bPathsRebuilt true, VisGroupData (typed owned
XComVisGroupData), WorldPostProcessChain (typed PostProcessChain),
PhysXSceneProperties struct of 138 opaque bytes, bDirtyComponents false,
and Tag WorldInfo. XComShell visibility and post-process object refs
14074 and 10661; intro refs 9972 and 7845.

Native ARM64 and Rosetta agree with independently decoded actual payload
hashes, config maps, full ordered actor references and all selected tags.
Three negative tests per map reject invalid world/actor/tag data mutated
only in transient memory. Ordered qualification hashes:
XComShell cb7f5c8cfbb0679bfaf14e445a50abdf9ed88ec5a8ada59b152ff98b20e072bb;
XPACK_Shell_Intro 47a0cdc5e76a094ad9bbe130df19026a539814776cbf2d7d692f8b6a3c642cf9.
Noncanonical/mixed actor class ownership is not guessed; actor references
are admitted as serialized identities, not instantiated actors.

The independent installed binary verifier now resolves 30 exact export
trie symbols and 27 instruction ranges. The actual LoadMap execution
chain at 0x100606b75..0x100606bdc calls LoadPackage, checked UWorld lookup
with literal UTF-16 TheWorld, assigns the returned object to _GWorld,
roots it through UObject::AddToRoot, then calls UWorld::Init. Later
0x100607bef calls UWorld::SetGameInfo; that real routine calls
UWorld::SpawnActor at 0x100974c11 and stores the resulting actor on
WorldInfo at native offset 0x768. Thus genuine world initialization and
GameInfo spawn precede the script InitGame path qualified earlier.

The installed UWorld::Serialize serializes PersistentLevel at native
offset 0x80 after base UObject serialization. ULevelBase::Serialize
serializes its leading object reference then actor array at native 0x60
(count at 0x68). UWorld::Init reads PersistentLevel 0x80, calls the
actual MakePrimitiveOctree and AllocateScene, handles the second actor
slot (null in both real maps), calls SpawnBrush on that path, constructs
UModel and invokes ULevel::SortActorList. These are concrete earlier
runtime dependencies, not safe hooks to skip. The next executable gate
is real UObject graph linking/initialization for the maps, including
native scene allocation, primitive octree, builder brush/model and actor
roster initialization. Only then can world-owned GameInfo and
BroadcastHandler be spawned. No GWorld pointer is assigned by the
qualification probe, no actor or scene fabricated, no actual menu
claimed. The original installed files are read-only.

Reproduce using inspect_world_map.py with actual cooked package root,
private decoder, separately compiled ARM64/Rosetta world-map probes and
isolated generated XComEngine.ini. qualify_constructor_defaults.py
also qualifies the expanded installed world native call-chain evidence.

### Actual actor/class/archetype links and builder brush construction dependency

The new native graph linker starts from both verified real map actor rosters
and the pinned actual Core/Engine/XComGame class packages. All 445 live
serialized actor references resolve to actual unique class declarations:
20 distinct class imports in XComShell, 19 in XPACK_Shell_Intro.
Mixed positive package roots are accepted only when anchored by an actual
top-level Core.Package export. Every class inheritance walk reaches
Engine.Actor and Core.Object. The exact class-default export is verified
for each actor type. Actor archetype references comprise 25 explicit
positive local archetype links on each map (12 and 11 different archetype
exports respectively); all chains retain the same actual class token and
are bounded/cycle checked. The remaining 187 and 208 actors have no
explicit serialized archetype; the actual ULinkerLoad::CreateExport
zero/nonzero dependency branch and UClass::GetDefaultObject fallback
calls are independently witnessed, not guessed live default contents.

All actual actor export payloads have a 26-byte state-frame prefix whose
first two object references equal the exact actor class reference. The
remaining prefix stays opaque. Complete tagged-property envelopes terminate
exactly at their export extent. Each tag has a real declared inherited
field with matching type and in-range static-array index. The narrow
ComponentProperty/ObjectProperty serialized-tag equivalence is backed
by actual native UComponentProperty RTTI parent UObjectProperty and
the same SerializeItem vtable entry at slot 92. Replicated ObjectProperty
declarations carry the native 2-byte replication tail when flags 0x20
are set, independently witnessed by UProperty::Serialize.

Exact observed graph counts:

- XComShell: 212 actors, 1494 tags, 440 component tags, 460 local object
  links, 20 cross-owner links, one external reference and one null.
  210 verified vector locations and 177 Rotator encodings.
- XPACK_Shell_Intro: 233 actors, 1884 tags, 506 component tags, 538 local
  object links, 32 cross-owner links, one external reference and one null.
  232 verified vector locations and 186 Rotator encodings.

For 993 local object links, actual target class ancestry satisfies the
declared property type. The remaining five Brush model links have exact
Engine.Model import and property-class identity but native-only class
registration (no serialized class CDO); they are explicitly labelled
native-only, never represented as initialized UModel objects. Each map's
single negative direct reference is the weather/light material
m_kDirectionalLightMI (M_Raindrop_A); it remains an unresolved external
import. Array/nested structs retain bounded opaque contents except
validated Vector/Rotator encodings; the full renderable component/mesh
resource graph has not yet been constructed.

The next real world initialization dependency is now precisely bounded:
UWorld::SpawnBrush uses the exported ABrush class identity and calls the
actual UWorld::SpawnActor with zero location/rotation; world Init subsequently
constructs UModel and sorts actors. Actual Engine.Brush class 5599 and
CDO 5600 resolve the same owned BrushComponent0 export 5601 via both
BrushComponent and CollisionComponent properties and the one-element
Components array; its actual class 5582 and CDO 5583 are verified.
Actual BroadcastHandler class 8077/CDO 8078 has its observed TickGroup
tag. None are fabricated as runtime objects. Native scene allocation,
primitive octree, native-only UModel serialization and construction,
component/mesh resource linking and instancing, and actual preload remain
the next executable gate before an actual world can own spawned actors.

The binary verifier now checks 46 exact dyld trie symbols and 37
instruction ranges, including ULinkerLoad::CreateExport/IndexToObject/
Preload, native property serializers, actual ABrush/UModel registrations
and SpawnBrush native call. ARM64/Rosetta graph probes match independent
Python rows exactly, including actual class/default links, archetype
depths, object reference identities, tag counts and negative corrupted
transient actor class probes. Qualification hashes:
XComShell 143794daed344677834a7bf87d5a693d12ae70917473ba35079c8a6ea26b8389;
XPACK_Shell_Intro daec8b875d36beceb073337a5310ba39d6899c1667e1ec5ecabba59ead2684db.
Reproduce with inspect_world_graph.py against installed cooked package
root, private decoder, architecture-specific probe and pinned executable.
No game launch, original edits, live actors or actual menu claim.

### Native component preload arena (actual startup maps)

An original ARM64 C++ preload arena now retains actual actor-owned
Core.Component subclass records, with exact owner, class, CDO, tagged
property declaration and copied value bytes. It is distinct from a live
original engine object: it performs no native constructor side effects,
component attachment or renderer allocation. It does not convert missing
or unqualified state into defaults.

The actual UComponent::PreSerialize native export is 0x100b64630, with
archive calls at 0x100b6464e and 0x100b64685 on the template/object and
conditional name fields; the retained fixture's first serialized 32-bit
word is zero, and its second 32-bit word is preserved without claiming
unqualified meaning. The original StaticMeshComponent and
SkeletalMeshComponent Serialize entries are 0x1006e2440 and 0x1006a6000.
The installed binary proof now checks 49 export identities and 41
instruction ranges. Nonzero serialized component prefix is explicitly
refused, not guessed; the source fixture remains unchanged.

Actual array declarations resolve inner fields before decoding. For
example Engine.SkeletalMeshComponent.AnimSets -> inner export 6831,
Materials -> 3250, ParticleSystemComponent.InstanceParameters -> 10967
(StructProperty, NOT an object array). Object/Component inner types
decode count and exact 32-bit reference list, bounded and validated;
nested struct arrays remain opaque. Exact direct reference class/owner
compatibility and native resource body serialization are not yet
qualified here; the arena retains local/import/null identity only.

Independent Python vs C++ record parity includes every property byte
via FNV-1a digest, each native-tail digest, field declaration, every
reference, owner, class, CDO and array slot. Input identities remain
pinned by the original cooked package SHA256 witnesses. Both native
ARM64 and Rosetta report identical:

- XComShell: 291 actual retained component records, 63,612 source bytes,
  936 tags, 120 positive/7 import/281 null references, 158 nonempty native
  tails comprising 10,972 bytes. Witness:
  28e3d1172b46e4122feb4381e0b48d42282332b33b56e824b174afb2a45dd719.
- XPACK_Shell_Intro: 309 records, 76,679 source bytes, 1,307 tags,
  178 positive/1 import/295 null references, 189 nonempty native tails
  comprising 19,979 bytes. Witness:
  e5a34faec1781e6e2288af5750129c34cb99433d92c461de29d345ef708f341f.

Reproduce with tools/inspect_component_preload.py <cooked package root>
<private decoder> <architecture-specific component-preload probe>,
after compiling tests/wotc_component_preload_actual.cpp as C++20 and
running tools/qualify_constructor_defaults.py <pinned executable>.
The actual runtime world initialization gate is NOT passed: component
native tails (347 instances), nested structs and resource bindings,
UModel construction/serialization, instance graph and scene creation
still require authentic implementation and verification. No genuine
menu has been rendered.

### Actual native UModel and visible StaticMesh geometry

Original native C++ now independently reconstructs actual startup BSP
and directly bound visible static-mesh render buffers, not synthetic
objects. The original UModel::Serialize and GetNodeBoundingBox
(0x100300fb0) instruction evidence pins bulk vector/point stride12,
BSP-node stride64, node first-vertex +0x10/count +0x36 and FVert stride24
(first i32 point-table index). The native parser checks class, exact
self/surface owner, bulk widths/counts, surface extent, point and
vertex-pool ranges; constructs real source-point polygons, per-node
AABBs and triangulated indices. Corrupted source width/point index is
refused. The 60-byte serialized surface records and remaining 956
native-tail bytes are not interpreted as materials/physics.

ARM64/Rosetta exact independently reproduced UModel results:
- XComShell: 3 models, 25 points, 10 polygons, 20 triangles,
  396 opaque tail bytes. Witness
  e351ef4c46e763e98025bb00f8061476bd7ce11b71682c2c8b01c8fec51ce8eb.
- XPACK_Shell_Intro: 4 models, 33 points, 16 polygons, 32 triangles,
  560 opaque tail bytes. Witness
  76497935fcd0396a5dd533d58e0bb3c205fe6ddc144521befabd9cc424f3fa6e.

The actual level-level UModel is empty in both maps. Five nonempty
brush/volume models bind precisely to their previously identified
BrushComponent owner. These are mainly invisible collision/volume
geometry, not a substitute for the visible scene.

The directly referenced local StaticMesh resource path is also
executable. It sequentially resolves installed tagged BodySetup and
collision/lightmap fields, actual bounds and owner reference, compact
collision arrays width6/8, native version18 single-LOD envelope,
and 53-byte material section records, then retains exact position
stride12, packed tangent/UV, optional RGBA colour and uint16 index bytes.
No signature scanning: the position start is derived through the actual
serialized material sections and matches all 60 referenced local mesh
resources. It checks finite positions against real serialized bounds,
material positive/import identity, exact section first/count/index
bounds and complete triangle index range; unsupported profile or corrupt
position width/triangle index refuses. The collision payload and
post-index tail are not executable physics or fully qualified native
resource objects.

Original binary witness pins 56 dyld trie exports and 56 ranges,
including UStaticMesh::Serialize -> native LOD array helper at
0x1006d9050 -> FStaticMeshRenderData::Serialize at 0x1006d6f50 ->
FPositionVertexBuffer::Serialize, FStaticMeshVertexBuffer::Serialize,
FColorVertexBuffer::Serialize and FRawStaticIndexBuffer::Serialize.
The native section-array helper at 0x1006d76f0 invokes actual section
serializer 0x100711920. No installed executable altered or run.

ARM64/Rosetta parity against an independent Python oracle (exact byte
fingerprints of each position, tangent/UV, colour, index and opaque tail
buffer and each actual section/ref identity):
- XComShell: 19 StaticMesh resources, 18,145 positions, 14,950 triangles,
  23 material sections, 32 local component bindings, 6 unresolved
  external mesh instances, 1,672 opaque tail bytes. Witness
  ffc4bdf631562e5509de268ec8c1d8bc0a97b16a6448f887fc56eb77b6d9e845.
- XPACK_Shell_Intro: 41 StaticMesh resources, 44,133 positions, 44,849
  triangles, 50 material sections, 62 local component bindings, zero
  external StaticMesh references in this subset, 3,608 opaque tail
  bytes. Witness
  a8bb56261374c609458c8bef9470f4c3a7c712ec90a2573075d7617a77f4357d.

Reproduce by compiling C++20 tests/wotc_model_geometry_actual.cpp and
tests/wotc_static_mesh_actual.cpp for the desired architecture and using
tools/inspect_model_geometry.py and tools/inspect_static_mesh.py with
the cooked root, private decoder and probe. Validate native call path
with tools/qualify_constructor_defaults.py and pinned installed executable.

Native scene still requires actual world-space component transforms,
visibility, materials/textures, animation/skinning, all transitive
resources, native object instancing and scene/renderer submission.
Resources not in the direct StaticMesh subset, imported mesh resources,
nested structures and all unqualified native tails remain unresolved.
The 62,278 positions and 59,799 triangles are real retained visible
asset geometry, not a rendered or playable game/menu.

### Actual world-space static subset submitted to native Metal

The installed actor update path is now tied to native binary evidence:
AActor::UpdateComponentsInternal → actual matrix helper at
0x10001e8c0 → UActorComponent::UpdateComponent. Native
UPrimitiveComponent::SetParentToWorld and SetTransformedToWorld
provide component-parent matrix multiplication and absolute-transform
flag branches. FGlobalMath initializes 16,384 sinf values (float
argument from index×2×pi/16384), with original rotator table indexing
(angle >> 2) & 0x3fff, and cosine offset +0x4000. Constructor, field
offset/scale/default/transform operation evidence is captured in 68
installed dyld symbols and 71 pinned instruction ranges, no original
native code execution.

The selected scene only includes actual actor classes
Engine.StaticMeshActor and XComGame.XComLevelActor whose serialized
map actor archetype is zero, actual component class is StaticMeshComponent
and whose component template import corresponds to the exact class
CDO-owned StaticMeshComponent0. Class CDO inheritance and the actual
XComLevelActor template inherited from Engine.StaticMeshActor are
applied. Explicit scale / vector-scale defaults are required from
actual CDO tags; omitted zero transform fields use the witnessed
zero-fill constructor/default profile. Stored locations, rotations
and scale overrides are decoded from actual tagged state. Unbased,
nonhidden and non-absolute-transform instances only; other classes
and dynamic/based archetypes are withheld, not guessed.

Original native actor/component matrix reconstruction runs on ARM64
and Rosetta; each stored actor input, every transformed matrix, and
world bounds match the independent Python oracle (1e-6 relative /
0.001 absolute float tolerance, no bit-exact libm claim):
XComShell 26 actual stationary instances, 6 withheld; world AABB
(-307707.875,-308035.875,-148.989)–(305569.875,308723.875,224470.922).
XPACK_Shell_Intro 56 stationary instances, 6 withheld; world AABB
(-288,-92.326,-148.989)–(910.669,572.326,532).
The six external mesh references in XComShell remain separately
unresolved, not part of the direct-local subset.

An ARM64 Objective-C++ offscreen Metal diagnostic uses the exact
cooked packed positions / uint16 index bytes uploaded per local mesh
and the reconstructed per-instance transform matrix. Native Metal
vertex and depth-rendered triangle submission completed on Apple M4
Pro; no game launch, window, input or audio. Inspection camera and
neutral derivative face shading are intentionally diagnostic. There
are no game material shaders/textures/lighting or authentic camera
state. The inspection camera excludes only extreme-size skyline
geometry to prevent a flat occluded frame; these remain retained
actual instances and are not asserted invisible in the game.

Actual locally saved 1280×720 output (not game screenshots or menu):
- xcomshell-static-diagnostic.png: 22 draws, 4 oversized
  inspection-excluded instances, 13,367 submitted triangles, 229,110
  uploaded bytes, 160,057 non-background pixels. PNG SHA256
  6152f6477fb9f6f1453218b9184bee22f5be2e51bca059947e6f85a7970be3c7.
  Visual inspection: actual street geometry and streetlights.
- xpack_shell_intro-static-diagnostic.png: 56 draws, zero inspection
  exclusions, 51,620 submitted triangles, 720,852 uploaded bytes,
  338,219 non-background pixels. PNG SHA256
  a7854c4a078beb4dc2f46fb1ab28412fc78de8f88454a91f827791b88aa5ee44.
  Visual inspection: actual roof/floor, columns, incubation-room
  equipment from the installed map.

Final one-frame observed GPU command duration 0.0795ms / 0.0860ms,
including no full game rendering features. Cold diagnostic
allocation/compile/render/PNG total 357.5ms / 294.7ms. These are
isolated diagnostic receipts, NOT actual game or full scene frame rate.
Earlier repeat PNG hashes match exactly although timing varied.

Reproduce the CPU probe with tests/wotc_static_scene_actual.cpp and
tools/inspect_static_scene.py <cooked root> <private decoder> <probe>.
Build its .mm counterpart using clang++ -std=c++20 -O2
-ffp-contract=off -fobjc-arc -Isrc -arch arm64 and Metal, Foundation,
CoreGraphics and ImageIO frameworks; supply the isolated destination
directory as the oracle's fourth argument. Rendered frames stay local
and out of source control.

Next actual scene gate is original material/texture/shader resources,
visibility and component overrides (including six imported meshes),
skeletal mesh animation, actual world actor/component instancing,
runtime camera and menu scripts. This is executable native rendering
of a real static map subset, not a complete original native scene,
playable executable, or main menu.

### Genuine source diffuse textures and authored intro camera key

The selected stationary scene now resolves each actual StaticMesh material
section with its real component Materials override array (non-null
overrides take precedence; null falls back to mesh section). Actual
MaterialInstanceConstant TextureParameterValues nested tagged arrays
are parsed for the exact Diffuse FName; local parent chain lookup
retains actual declaring material, selected material and parent.
Unresolved external materials/textures, multilayer master-material
parameters (e.g. Bottom_Diffuse/Mid_Diffuse), unsupported resource
types and compiled shader/lighting graphs are not substituted. The
original GetMaterial and GetTextureParameterValue native routines
confirm override and null-to-parent fallback; only exact Diffuse
parameter bindings are visualized, not the full original shader.

Actual local Texture2D metadata provides original BC1/PF_DXT1 or
BC3/PF_DXT5 format, selected source mip width/height, signed bulk
sentinel/byte range and TextureFileCacheName. Engine.Texture CDO SRGB
true is verified (explicit Texture2D override honoured); source art
bulk extent and selected mip block size are checked. Three exact
allowed existing cache names map to their installed .tfc files;
opened source revision, bounded read, 0x101 external bulk record,
0x9e2a83c1 Kraken wrapper and exact block range/decoder output are
verified. Select highest available mip not exceeding 1024 pixels,
without changing any original cache. Independent Python checks
the exact packed disk bytes and decoded BC bytes. Invalid bulk
flags and unqualified TFC cache identity refuse. Actual packed UV0
is derived from the native vertex factory (8-byte tangent pair
followed by half2/full float2); native Metal directly samples the
original BC texture bytes. Neutral material and lighting remain
diagnostic for unresolved sections.

ARM64/Rosetta independently agree on actual selected texture
resource bytes and effective section bindings:
- XComShell: 31 effective material sections; 8 local exact Diffuse
  bindings; 5 decoded source BC textures, 4,194,304 bytes. Witness
  3575756cf0595f50359ad90da1be3d98354cfa490203cc61379282daa78668fc.
- XPACK_Shell_Intro: 66 sections; 49 local exact Diffuse bindings;
  14 source BC textures, 10,485,760 bytes. Witness
  f93192ec7d436cc7ec0e82dc2000e5be7d4130ed9ffa5874d75d33740f2bd760
  (includes actual authored camera row).
- Independent installed binary proof: 79 exported identities and 82
  pinned ranges including UTexture2D::Serialize, FTexture2DMipMap,
  FUntypedBulkData, static vertex factory, material selection and
  FRotator::MakeFromEuler / Matinee track native routines.

Native Apple M4 Pro actual offscreen textured diagnostics
(1280×720, locally stored, not game screenshots or playable UI):
- xcomshell-diffuse-diagnostic.png
  27 submitted sections, 8 textured (7,916 triangles); 13,367 actual
  triangles total; 160,057 non-background pixels. PNG SHA256
  00f1d53b00a01c16c5bd568b6e43e22399f787ffd360bbe4d4b6ff40ffd166d9.
- xpack_shell_intro-diffuse-diagnostic.png
  66 submitted sections, 49 textured (49,389 triangles); 51,620
  actual triangles total; 338,219 non-background pixels. PNG SHA256
  e66df4c9a71cce654b899f4a3c0a39cc0e0b118012455e2e7c57cfb8231da77f.

The actual authored camera key is also independently linked in the
intro level: InterpData#3 export2771, SeqAct_Interp#3 action8094 Data
variable references that actual InterpData, Cam1 variable references
SeqVar_Object8122 whose ObjValue is actual CameraActor#1 export2465.
Director track2802 cuts to group Cam1 export2783 at -0.566667 seconds.
Its movement track2820 provides exactly one synchronized position/Euler
key at 2.0 seconds, empty group lookup, IME world (actual enum
IMF_World=0) / IMR_Keyframed=0 defaults and real FOV track2807=90°.
Source CameraActor has no Base ref (identity world reference frame);
its aspect comes from actual CameraActor CDO. Original native
FRotator::MakeFromEuler uses Euler Y,Z,X with 182.04444885253906f
degrees ratio/truncation. Authored projection uses its actual
key pose/FOV; diagnostic near/far planes rather than an unverified
original projection state. No arbitrary Matinee interpolation or
runtime activation is asserted.

xpack_shell_intro-authored-key-diagnostic.png is an actual native
textured still at that authored key: 66 draws / 49 textured
sections / 49,389 textured triangles / 51,620 total triangles /
790,613 non-background pixels. PNG SHA256
b020ddfc4651300193bb288dc52191c1c732ca06b10288829a2a227329416114.
Visual inspection identifies the actual dark/red equipment, chairs,
incubation apparatus and texture markings at the authored camera
angle. Remaining unresolved geometry/materials visibly neutral or
absent; this is NOT a screenshot of live game/menu. All three PNGs
repeated identical hashes. Final one-frame GPU receipts 0.0801ms,
0.0818ms, 0.0670ms and cold diagnostic 119.5ms, 96.5ms, 30.1ms
respectively; not a full-game performance claim.

Reproduce with C++20 tests/wotc_diffuse_actual.cpp and
tools/inspect_diffuse_resources.py <cooked root> <private decoder>
<probe>; native Metal .mm counterpart clang++ -std=c++20 -O2
-ffp-contract=off -Isrc -fobjc-arc -arch arm64 with Metal, Foundation,
CoreGraphics and ImageIO frameworks, optional fourth oracle argument
isolated output folder. All imported assets, source cache files and
installed executable remain untouched. Next gates: actual imported
mesh/material resources and multilayer parent shader graphs, normal/
mask/light maps and original lighting, skeletal geometry/animation,
full object world state and real activation of the camera/Matinee
selection through startup script/sequence events, actual Scaleform/UI
menu. No real runtime active main menu or playable native build.

### Cooked material graph and dynamic source dependency gate

Native ARM64 and Rosetta agree with an independent read-only source oracle:
* XComShell: four local master materials, 287 serialized expression slots, 98 retained expression nodes, nine explicitly null output expressions, 62 dynamic component resource references, six distinct local skeletal mesh payload byte witnesses; 972f20b918591a925d5e91a55ea85de52aac9c4bfe50ef6642367e5c8d93c5cc.
* XPACK_Shell_Intro: six local masters, 588 slots, 168 retained nodes, 16 explicitly null output expressions, 61 dynamic references, six distinct local skeletal mesh payload witnesses; e6eb18351d2f47efbfccde6ac2dfc70245fcfdedd9b900e7beed64b2a64d9e61.
* Original cooked graphs are not full editor graphs. For example, Buildings_VP's DiffuseColor, SpecularColor, Roughness and Normal expression connections explicitly serialize zero. Props_SD likewise serializes null DiffuseColor/SpecularColor/Roughness/Cavity while retaining concrete Normal/EmissiveColor/OpacityMask parameter-node connections. Native trailing material bytes are retained opaque and fingerprinted. Do not reconstruct missing expressions or represent a neutral shader as the original. The installed PC D3D SM4 shader-cache package is the next candidate for exact compiled material semantics.
* Named dynamic source links include SkeletalMesh, PhysicsAsset, AnimTreeTemplate and AnimSets. Exact signed references and full package/owner paths are validated, plus independently hashed bytes for local SkeletalMesh resources. This is source binding, not skeletal deserialization, skinning, animation playback, active camera selection, native scene publication or a playable menu. Original files untouched.

### Cooked skeletal LOD/render buffers and exact skin-weight gate

The independent C++20 reader now qualifies real local skeletal mesh resources through the packed GPU vertex buffer: serialized bound/material references, reference skeleton (52-byte records), parent-child graph and depth, single LOD with 13-byte sections, 16/32-bit indices, active/required bones, cooked chunk ranges and maps, exact float/half UV stream, global reference-bone identity for each nonzero vertex influence. Every packed weight sum is 255; every section index is contained in the original chunk. Null original material slots remain unresolved. No animated mesh instance or scene proxy has been published; post-GPU-buffer data (including color/alternate influences) remains opaque.

ARM64 and Rosetta receipts agree exactly with independent Python source-byte oracle, with corrupt weight mutation refused on each mesh:
* XComShell: 6 resources, 781 reference bones, 49,633 vertices, 77,902 triangles, 17 chunks; SHA256 28e150fa677639d6a55f17f48bfa281aea91dd08650c099610ddb51faa00b3ec.
* XPACK_Shell_Intro: 6 resources, 786 reference bones, 44,957 vertices, 72,220 triangles, 16 chunks; SHA256 ff87d7b66514b68657da8df6b2b43fe3f5da79b78d98be88533423d797c70695.
* Original installed Intel binary proof now covers 83 exact exports and 90 pinned ranges, including USkeletalMesh::Serialize, FStaticLODModel::Serialize, packed vertex serializer and SetVertex offsets, original section/LOD/chunk helper callsites. The code does not execute original binary or change installed data.

### Original compiled material shader cache directory

The installed refshadercache-pc-d3d-sm4.upk contains an authentic Engine.ShaderCache export (861,743,564 logical bytes, read using bounded original source windows). Sequential native record endpoints, not magic scanning, lead to the full shader map table at logical 843,014,012. Native ARM64 and Rosetta independently match the source oracle:
* 150,481 unique compiled-program GUIDs, 84,087 pixel and 66,394 vertex records, 51 shader types; all 12,877 serialized material static-permutation maps, 286,064 exact shader GUID/type references, 30 vertex factory types. Every referenced shader GUID resolves to its matching typed original header and the table ends at EOF. Static parameter key bytes (including numbered FNames) are retained; static variants are not guessed.
* First 128 original programs fully decoded as DXBC containers with 784,780 bytecode bytes, 11,218 instruction boundaries, 726 reflected resource bindings and 1,397 signature entries; corrupt DXBC extent rejected. Exact original FName/GUID/source-hash, program offsets, pixel/vertex stage, reflection register/semantic and token envelopes retained.
* Witness SHA256 c086f70170084db1f35fea80a74f6cc0246b64282d6091d9359c6f2fec8107ed. Native original binary receipt: 86 exact export-trie symbols/98 pinned ranges, including UShaderCache::Serialize, FShader::Serialize, FMaterialShaderMap::Serialize and four static-parameter serializer callsites.
* No DXBC instructions execute yet. Real runtime material-instance permutation selection, resource/uniform expression binding and a native shader translator are separate required gates. The original shader bytecode is read locally and not stored in source control.

### Original per-material permutation and program selection

Using the exact original FMaterial and UMaterialInstance serialization callsites and the compiled map table, native matching now compares complete static keys normalized only by exact cross-package FName bytes and instance number. Masters use the default/no-overrides key only when the observed resource prefix is qualified. Static MICs use complete end-of-payload parameter set matches; no partial match, fuzzy names or nearest variant. Unknown/ambiguous and inherited instances remain unresolved. This is authentic compiled material identity, not a claim that a particular pass is active at runtime.

* XComShell: 173/175 local master defaults and 66/78 static MIC variants uniquely matched.
* XPACK_Shell_Intro: 118/118 local master defaults and 59/78 static MIC variants uniquely matched.
* Genuine AdventFloorDetailsA and AdvAssaultRifle_MATINST in both maps: all 6 original FLocalVertexFactory floor programs and all 6 original FGPUSkinVertexFactory rifle programs decoded through the actual selected material map in each world (24 source program occurrences, 126,000 bytecode bytes). Actual shader type, GUID, physical/logical code identity, stage, reflection and instruction counts match the independent oracle. No choice of runtime light/pass policy is asserted.
* ARM64/Rosetta witness SHA256 44f88117d5afca4bc5670f58d325bf8a41f58d0b5bcc05a3e62be87cac89b5ee; native binary receipt 89 exact export-trie symbols and 101 pinned ranges including the original FMaterial::Serialize and UMaterialInstance::Serialize static-parameter call ordering.

Next requires original uniform-expression evaluation and binding, DXBC-to-Metal execution, and actual frontend scene/sequence activation. No game launch or original file modifications.

### Original selected vertex program executing in native Metal

The original AdventFloorDetailsA static-permutation LocalVertexFactory
base-pass vertex shader is now decoded instruction by instruction from
the installed D3D SM4 cache, translated to Metal source, compiled and
run on an Apple M4 Pro. This is original shader arithmetic rather than
a manually substituted vertex shader. Unsupported token semantics,
relative addressing, unknown resource types and uninitialised lanes
fail closed. Native binary proof expanded to 96 exports and 107
pinned ranges, including original matrix bindings, determinant sign,
view parameters and the white missing-colour buffer initialization.

The native Metal probe exercises both compute register output and
real indexed drawing of the exact actual static mesh resources; ten
original map instances, 52 vertices, 32 triangles, 50 arithmetic
instructions and fourteen verified original constant-register
identities. Every one of 1,664 GPU output lanes matches an independent
Python source-token interpreter to max absolute 0.0002692; native CPU
interpreter/GPU max difference 0.00006104. Authored Cam1 and alternate
inspection views both draw visible source geometry (20,744 and 18,884
pixels). The camera is a declared diagnostic view with stationary
no-jitter and no-pre-view-rebase settings, not the active game camera.
The fragment shader explicitly visualises UV output; original pixel
shader, uniform expressions, materials, lighting and runtime
activation remain unresolved. The generated PNGs are diagnostic, not
a main menu or performance benchmark.

Reproduce: clang++ -std=c++20 -O2 -ffp-contract=off -fobjc-arc
-Isrc -arch arm64 tests/wotc_dx_vertex_actual.mm with Metal,
Foundation, CoreGraphics and ImageIO frameworks; run
tools/inspect_dx_vertex.py <cooked root> <private decoder> <probe>
<diagnostic output prefix>. Original bytecode is read from the local
authorised installed cache, not committed. No game launch, original
file modifications or playable menu.

### Original floor pixel uniform-expression and reflected texture-slot gate

The cooked selected AdventFloorDetailsA shader map contains a redundant
exact static permutation key followed by retained native uniform
expressions, even though many editor graph outputs were stripped. The
strict native reader validates that key and selected expression profile,
reads 3 vector, 3 scalar and 5 texture expressions, and rejects
unsupported trailing data instead of guessing. Actual local material
instance property overrides retain six explicit parameters (two scalars,
one vector, three original texture references) independently witnessed.
Native binary evidence covers FMaterialShaderMap::Serialize,
FUniformExpressionSet::Serialize, texture resource fallback and the
real shader binder index-format strings (101 exact exports, 115 ranges).

Two actual compiled floor base-pass pixel shader variants each use
texture slots 0–4: Damage_Normal, Normal, Damage_Diffuse, Diffuse and
Masks. Exact direct local MIC references resolve Normal=8670,
Diffuse=8668 and Masks=8669; the two damage textures do not have direct
overrides and are deliberately unresolved (not replaced by zero/white).
The actual compiled FRSMPixelShader has independent register slots 0–2
that correspond to uniform expression indices 2, 3, 4, respectively:
Damage_Diffuse, Diffuse and Masks. The differing register vs expression
indices are important and independently verified. Native ARM64 and
independent Python source oracle agree exactly, witness SHA256
2344843dd93165e6cf6666850446821d84412284243a2acee2d17550fadfaa06.

No original fragment shader has been executed: imported default textures
and runtime material render-proxy/uniform contexts, pixel instructions,
constant-buffer variables, sampler state and lighting still require
qualification. No game launch, original files changed, or fake menu.

### Actual compiled floor pixel texture fallback resources

The installed cooked XComGame package, not the matching Materials_SF
filename or startup map, uniquely owns exact typed Materials.DevTextures
and Materials.Approved exports. Full mixed signed reference owner paths
(including numbered FNames) resolve actual floor MIC Parent -286 to
XComGame #163206 Props_SD_Opaque. The original FMaterial resource table
has 10 entries, all six imported texture references resolve uniquely
in XComGame, three local textures retained, one explicit null retained.

Native original texture expression serialization and virtual dispatch
were pinned independently: FMaterialInstanceConstantResource checks
its exact named direct overrides then delegates to parent's render proxy;
FDefaultMaterialInstance's texture query returns false with a valid
material resource and otherwise delegates to the engine fallback proxy.
The compiled expression then uses its FMaterial texture-index array.
Hence for the declared valid selected material resource (not a live
observed renderer), index 0 resolves Materials.DevTextures.Nrm16
XComGame #165779, and index 2 resolves Materials.DevTextures.EmsOpc
#165772. Parent editor Damage_Normal and Damage_Diffuse connect to
separate Brick_Rubble_A texture nodes; these are not silently substituted
for the compiled resource-index fallback. The true active runtime
render-proxy/material-resource validity and sampler state are still
unobserved.

Both fallback mips are exact original 256x256 PF_BC5 payloads of 65,536
bytes, recovered from installed Lighting and World TFC files using the
private standalone decoder and independently compared byte-for-byte.
Native ARM64 and independent Python agree exactly, witness SHA256
517a0bbcd348b2c2c43234d6c4af8fa7f13d769dbfab3454fd651bde4d3f3892.
The native binary proof covers 106 exact exports and 121 pinned ranges.
Raw BC5 support is opt-in; its GPU texture format/colour interpretation
and sampler state are not yet claimed. No original fragment execution,
game launch, original changes or fake menu.

### Original RSM pixel constant-buffer input closure

Opt-in complete SM4.1 constant-buffer variable reflection preserves
original descriptor names, byte offsets, extents and flags. The
selected original floor program FRSMPixelShader (0x5920f39e3ee4e847bc25416f9bd11ebc,
logical bytecode offset 709008324, 4004 bytes) marks exactly three
variables live: UniformPixelVector_0 at byte 688 / cb0 register 43,
UniformPixelVector_2 at byte 720 / cb0 register 45, and
DiffuseOverrideParameter at byte 48 / cb2 register 3. The larger
regular base-pass program also uses renderer lighting and other
constants; do not substitute the RSM reflection for it.

The selected floor MIC has no SelectionColor or TintColor override.
Its valid-resource default vector proxy returns false, so the
compiled default vector expressions are the qualified declared values
(0,0,0,1) and (1,1,1,0). Original FSceneView ctor sets
DiffuseOverrideParameter to exactly (0,0,0,1), and original
SetViewParameters/WithOverrides copies it into the pixel offset
constant buffer. This qualifies the default unmodified/unselected
declared scene inputs, not actual active RSM rendering. Runtime
override selection is not observed.

ARM64 and independent source oracle match the expanded variable
witness SHA256 09a8ffd5ed6de615f334cd667812b348c0e392f01a678ad9dff8250c224487cc.
Original binary proof 109 exact exports/127 pinned ranges.
Sampler evidence: inherited Texture CDO explicitly TF_Linear; actual
Nrm16/Normal are WorldNormalMap and other direct textures omit group.
Installed SystemSettings defines anisotropic min/mag and point mip
filter for World and WorldNormalMap; original GetSamplerFilter consults
LOD group when texture filter is nonzero and clamps it to global limit.
The runtime sampler policy, native BC5 format mapping and true mip chain
state are still separate gates. No shader output was fabricated.

### Original RSM reflectance fragment executing on native Metal

The exact original selected FRSMPixelShader bytecode is now decoded
and translated instruction-by-instruction to Metal, including the
original arithmetic, swizzles/masks, absolute/negated operands,
comparison/move-conditional bit semantics, saturation and three
zero-bias source texture samples. Unsupported opcodes/registers
fail closed; an original-token mutation was rejected.

The selected actual material's original EmsOpc BC5 fallback and
local Diffuse/Masks textures provide **all 31 original BC mip
levels**. The original D3D11 constructor sets PF_BC5 specifically
to DXGI format 83 (BC5_UNORM); the texture is not incorrectly
treated as sRGB just because its UObject SRGB flag is true.
Native Metal uses the matching BC5_RGUnorm format. Independent
texture class enum/CDO, source tags and installed desktop
SystemSettings verify declared TA_Wrap, TF_Linear, anisotropic
min/mag (max 4), point mip filter. This is a declared baseline
diagnostic context, not a claim of observed live quality settings.
Original source mip bytes and each independent decoded payload
are fingerprinted and matched.

Actual original source vertex shader supplies verified COLOR0 and
TEXCOORD0 varyings; the original RSM pixel shader executes on
Apple M4 Pro at all used original constant registers. Compute test
uses explicit top resident mip (zero bias fixture); fragment draw
uses original implicit derivative sampling with bias 0, all mips
resident. Independent Python source BC decoder and original-token
interpreter compare all 52 actual source vertex-input probes:
* independent BC texture sampling max abs 0.002714;
* original-token arithmetic vs GPU samples max abs 1e-9;
* end-to-end independent source BC/pixel max abs 0.0004941.
* 21 original arithmetic/sample instructions, 10 source mesh
  instances, 32 actual triangles; authored camera view 20,744
  pixels, alternate inspection view 18,884 pixels. Actual one-frame
  GPU receipts 0.738ms and 0.027ms. Not a full-game benchmark.

The two private PNGs show dark actual floor reflectance and original
texture details. This is **RSM reflectance diagnostic, not the lit
base-pass shader, actual RSM shadow-light camera, or a game menu**.
Next gate: original five-render-target base-pass shader with actual
lighting/global context; native scene activation, actor state,
animation and Scaleform UI remain unresolved. Original files and
game process untouched. 112 exact original binary exports and
130 pinned ranges. Reproduce with native ARM64
tests/wotc_dx_rsm_actual.mm and tools/inspect_dx_rsm.py, using
the original local package/TFC data and existing private decoder.

### Native original opaque base-pass, five diagnostic render targets

The selected original compiled no-lightmap/no-sky/no-translucent-FOW
floor pixel shader is now translated and executed on Metal with its
exact 67 arithmetic/sample instructions. Its eight constant register
reads are qualified against the original native code and actual
material expression/default/override witnesses. The original viewport
constructor's default unmasked flag pair and original opaque ambient
setter establish the declared (0,0,0,1) ambient/sky value; this does
not assert that a live engine's viewport has identical dynamic flags.
The original component LPV filtering property is inherited from its
real source classes/templates and copied into the primitive scene
flag. Unknown contexts or component policies fail closed.

The selected material uses five actual source textures, including the
original BC5 fallback normal and source detail normal. There are 46
resident original mip levels across the five textures; two source
chains stop before the mathematical full count. No missing mip is
synthesised. Source bytes and mip payloads are checked independently.
The original vertex shader feeds the original pixel shader varyings
with original interpolation declarations. Compute diagnostics compare
52 source vertex probes using explicit mip 0; real fragment draws use
implicit derivative sampling with original zero sample bias. Native
floating-point attachments are diagnostic readbacks, not a claim
about the original GBuffer formats, light rendering or compositing.

Observed ARM64 Apple M4 Pro result:
* 10 actual source floor instances, 32 triangles, authored camera
  20,744 pixels, alternate diagnostic camera 18,884 pixels.
* Independent BC sampling max abs 0.002714; original token arithmetic
  vs GPU outputs max abs 6.20e-8; end-to-end independent source BC
  plus original pixel max abs 0.003337.
* Single GPU command receipts 0.4285ms and 1.0161ms respectively;
  not a full engine benchmark.
* 120 original binary export identities and 141 exact pinned native
  ranges, including primitive LPV flag and opaque ambient setter.

Reproduce with tests/wotc_dx_basepass_actual.mm and
tools/inspect_dx_basepass.py using authorized installed source packages
and the separate private decoder. Ten PNGs (five per camera) expose
raw target outputs. They are not the final lit scene or the menu.

### Genuine shell-camera activation path (not yet executed)

Actual XComGame.XComShell.Running state export 96587, stored script
301 bytes, memory 393 bytes, contains a virtual DoRemoteEvent call at
stored script offset 210 with the actual ShellMenuReady NameConst at
219 and an empty optional parameter before EndFunctionParms. The
actual XComGameReplicationInfo.DoRemoteEvent function declaration is
export 92562. The same state contains GetMapManager, IsStreamingComplete,
HideLoadingScreen, then Show and DelayedClearCameraFade calls/names.
The authored map's real Main_Sequence (8109) connects remote event
ShellMenuReady (8108) to ToggleCinematicMode (8103), then camera
transition Interp (8097), Completed to looping ShellCameraLoop
Interp (8094); the existing authored Cam1 witness is its camera track.
A separate StartCharacterPool remote event (8107) starts fade-down
Interp 8095, Completed to the loop's Stop input. These are exact
serialized source links, not a substitute event dispatcher or an
execution receipt. Next gates: actual world/streaming and latent-state
execution, remote event dispatch and Matinee activation; deferred
GBuffer lighting/composition, skeletal animation and Scaleform UI
remain unimplemented.

### Actual Running state latent entry and scheduler gate

Qualified actual XComShell.Running Begin label and first bytecode
instruction, Engine.Actor.Sleep native index 256 with original
0.001000000047 binary32 seconds. Native executable registration
identities Actor::execSleep, execPollSleep and ProcessState, exact
stored latent token 0x180 and tick predicate are pinned. The original
poll subtracts elapsed binary32 tick time, then clears the state's
latent token iff the remaining value in binary64 is strictly less
than elapsed tick time multiplied by 0.5. ProcessState checks that
token before proceeding. The portable bounded state frame preserves
actual stored resume PC 8. Actual ARM64 independent source oracle
passed 0.25ms ticks (4 ticks to resume), 1ms (1 tick) and 60Hz (1 tick),
including exact binary32 remaining values and latent token, not
wall-clock sleeps. Original code did not launch.

The next actual nested context expression resolves Engine.Actor.WorldInfo
and Engine.WorldInfo.MyLocalEnvMapManager before SetEnableCaptures.
A qualified live world/environment manager is essential before
advancing; absence of a serialized override is not a live null
pointer assertion. Hence this is an exact state instruction and
scheduler fixture, not execution of a live original Shell instance.
The actual XComGameReplicationInfo.DoRemoteEvent function itself has
61 stored script bytes, 89 memory bytes, zero native function token:
execute that original script and its actual sequence context rather
than substituting a remote event shortcut. Reproduce with
tests/wotc_shell_latent_actual.cpp and tools/inspect_shell_latent.py.
123 exact symbols and 145 pinned ranges qualify native behavior.

### Actual WorldInfo environment manager construction statement and setter

Actual XComShell cooked world 12938, PersistentLevel 4014 and WorldInfo
12939 supply the source identity and parent binding. Engine.WorldInfo's
original PreBeginPlay #12710 (826 stored bytes) contains at offset 713
the actual assignment MyLocalEnvMapManager = Spawn(
class'X2LocalEnvMapManager', self, six omitted arguments). The final
function is Engine.Actor.Spawn #398. Actual manager class #26621,
CDO #26622, and WorldInfo property declaration agree on class identity.
Original manager constructor/class size registration and Boolean equality
and conditional native branches are pinned. The source-backed candidate
retains the world/level/owner IDs and actual reflected class/CDO fields.
Independent source/default walk confirms initial bEnableCaptures=false,
bDoneWithInitialCaptures=false on the declared constructor path.

The complete original SetEnableCaptures #26617 script, 36 stored/52
runtime bytes, executes on the reflected two-field candidate: assign
bEnableCaptures to argument, compare the actual argument to true via
native index 242 (EqualEqual_BoolBool), conditionally clear
bDoneWithInitialCaptures, return. All four input combinations independently
pass native ARM64, including false preserving an already-completed
capture and true clearing it. This is not a shortcut or assumed toggle.
No candidate is inserted into a live global world: original SpawnActor
class checks, collision, ownership, actor callbacks and earlier
PreBeginPlay lifecycle remain unqualified. The actual native manager
class constructors proof is now 128 exact symbols/150 pinned ranges.

Actual XComShell CDO explicitly selects XComShellController,
XComShellGRI and XComShellHUD. Actual Engine.Actor.GetALocalPlayerController
scans the engine local-player array in index order and returns the first
non-null player controller pointer, not any world controller. This
requires real ULocalPlayer::SpawnPlayActor -> UWorld::SpawnPlayActor /
login state; no fabricated player inserted. XComGameReplicationInfo
DoRemoteEvent gets that controller, guards on non-null and then calls
actual Engine.PlayerController.RemoteEvent; latter calls
InternalRemoteEvent which locates the actual Sequence, queries remote
events, checks event name and invokes CheckActivate. All these still
require the world/sequence and actor runtime activation path. No
ShellMenuReady event has been dispatched and no interactive menu is
claimed. Reproduce via tests/wotc_shell_environment_actual.cpp and
tools/inspect_shell_environment.py using actual installed local files.

### Native local-player lifecycle binding and actual Login first branch

Installed native ULocalPlayer::SpawnPlayActor checks UWorld::IsServer,
whose exact decision is false if either active driver has a server
connection and true otherwise. Both pointers are checked independently.
The nine possible driver-state pairs pass native ARM64. This is a pure
qualified predicate, not an actual connection/NetDriver bootstrap.
The original local-player native flow resolves GetUniqueNetId and the
local-player array ordinal (255 if absent), calls UWorld::SpawnPlayActor
with role byte 1, then assigns its result to UPlayer+0x68. UWorld's
native path calls the actual ENGINE_Login callback via ProcessEvent;
only a non-null returned controller receives player index, player
association, local/remote role, and ENGINE_PostLogin. Both global
callback name identities and direct native callsites are pinned.
No pointer is fabricated on incomplete Login.

Actual XComShell resolves Login to inherited XComGame.XComGameInfo.Login
#96514 (1,181 stored / 1,697 memory bytes) and PostLogin to actual
XComShell.PostLogin #96575. Its first bytecode assignment sets bAdmin
false; native index 130 implements short-circuit Bool AND against
GameInfo.bUsingArbitration and bHasArbitratedHandshakeBegun. The observed
first false branch skips to stored PC54/runtime PC82. The true/true
branch assigns error from actual inherited GameMessageClass, whose
actual GameMessage CDO MaxedOutMessage matches installed INT text, and
returns None. Independent package/default/localisation oracle verifies
all four input combinations and the unread second operand when the first
is false. Source-declared initial arbitration fields are both false;
that is not a claim about a live session after InitGame.

The accepted first branch's next actual dependency is GameInfo.BaseMutator,
then its actual runtime callback. The remaining Login body, actual
GameReplicationInfo and PlayerController creation/SpawnActor callbacks,
GetUniqueNetId and PostLogin still gate creation/binding of the true
local player. No event/menu execution is claimed. Native receipts:
135 exact export symbols and 157 native-range pins. Reproduce using
tests/wotc_shell_login_actual.cpp and tools/inspect_shell_login.py.

### Actual mutator option branch, native SpawnActor class gate, GRI lifecycle

The original UClass::Serialize native routine delegates UState::Serialize
then loads class flags into native offset 0x138; the original
UWorld::SpawnActor rejects mask 0x02000001 and rejects non-Actor ancestry.
The actual serialized class flags and class hierarchy are parsed directly.
BroadcastHandler, X2LocalEnvMapManager, XComShellController and
XComShellGRI pass this original class-only gate, whereas actual abstract
Engine.Mutator and Engine.Info fail it. The original later
StaticConstructObject call is pinned, but remapping, archetype/collision
checks, level membership and native lifecycle callbacks still require
qualification. Passing this gate is not a completed SpawnActor.

The actual Engine.GameInfo.InitGame options loop at stored PC681 calls
the original ParseOption with literal "Mutator", assigns local string
and tests != empty before the AddMutator loop. Native ARM64 executes
this actual ParseOption via the existing original option VM and independently
matches four cases: empty or Difficulty-only options select the original
runtime jump target 1182 (0x49e), while explicit Engine.Mutator or a
comma-separated request retain the exact source strings and remain
blocked pending actual AddMutator class loading and creation. Installed
BaseEngine.ini LocalOptions is empty and DefaultEngine.ini has no override.
This does not establish a live session's BaseMutator is absent (mods and
other startup callbacks may populate it).

The actual XComShell map's world12938/level4014/WorldInfo12939 and
XComGameInfo.PreBeginPlay inherited call resolve original Engine.GameInfo
PreBeginPlay #13394. Its actual first operations copy MaxDynamicBandwidth
to AdjustedNetSpeed then call SetGameSpeed. It then spawns GRI via
GameReplicationInfoClass (seven omitted arguments), assigns the result
to GameInfo.GameReplicationInfo and WorldInfo.GRI, and calls
InitGameReplicationInfo. The actual shell class selects XComShellGRI.
The genuine original InitGameReplicationInfo script assigns
GameReplicationInfo.GameClass from self.Class (XComShell) then dispatches
ReceivedGameClass, whose actual override is XComTacticalGRI.ReceivedGameClass.
A source-bound GRI candidate executes that exact class assignment,
retaining source world/owner and class/default identities. No
ReceivedGameClass dispatch occurred because true SpawnActor and earlier
lifecycle remain incomplete; the original ReceivedGameClass body invokes
inherited code then creates several actual manager objects. Original
SpawnPlayerController also resolves the actual PlayerControllerClass,
location/rotation parameters and omitted arguments, but is not invoked.

All six class eligibility cases, four mutator inputs, and exact GRI
source/owner/callback/assignment pass independent actual-source ARM64
oracle. 137 exact original symbols and 160 pinned native ranges.
Reproduce with tests/wotc_shell_spawn_actual.cpp and
tools/inspect_shell_spawn.py. No fabricated pointer, global world,
real local player binding or menu claim.

### Registered native portable environment actor in actual XComShell source world

A bounded, owned portable runtime registry now constructs an actual
source-derived X2LocalEnvMapManager instance rather than only running
its isolated scalar predicate. It imports actual cooked world/level
identity and all actor roster references/classes, preserving original
null slots; roots retain verified imported native class identity
without inventing script CDOs for absent native root declarations.
Actual unique-name algorithm increments the class counter and checks
same outer/name (including every source export). A fresh portable
registry gives a new stable handle and class bucket entry. These are
portable handle indices, not original process global UObject indices;
only the fresh append branch is supported (free-stack reuse remains
unimplemented). The native AddActorToLevel and SetOwner child append
and GainedChild callback paths are independently pinned.

The actual source manager inherits 24 tagged default values. Its
explicit collision enum is COLLIDE_CustomDefault (the base Actor's
enum is COLLIDE_NoCollision); actual inherited collision Boolean fields
are absent/zero and there is no Components or CollisionComponent
default. Original SetCollisionFromCollisionType returns without a
collision component; original CheckEncroachment returns false when
bCollideActors is clear, and InitRBPhys skips the empty component
array. This is the narrow source-backed noncolliding/no-component
path, no collision simulator for other actors. The earlier native
allocation/constructor zero/default-copy path and native World
BeginPlay flag order are independently pinned. Only the declared
fresh standalone, no-mutator startup context is admitted; it is not
a claim about a live session's state.

The actual WorldInfo.PreBeginPlay source spawn plan determines
WorldInfo owner and class. The registry validates the lifecycle before
insertion, then executes ownership callback, portable InitExecution
state frame, actual selected inherited PreBeginPlay relevance branch
(GameInfo.CheckRelevance true when declared BaseMutator absent), empty
original PostBeginPlay and complete original SetInitialState script's
Auto path (actual class/superclass metadata has no script states).
It then assigns the registered manager handle to the WorldInfo field.
The portable state frame records class node/zero latent opcode; it is
not the native binary ABI. Unknown earlier real global lifecycle,
class remapping, nonempty physics/component paths and mutated state
are refused, not silently substituted.

Observed actual-source ARM64 receipt:
* source world12938 / level4014 / WorldInfo12939, 214 initial roster
  slots, 215 after insertion;
* newly allocated X2LocalEnvMapManager FName instance1, portable
  handle215, outer2 and WorldInfo/owner3; owner child list is [215];
* 24 inherited retained source default fields; class bucket1;
* state frame, pre/post lifecycle and script initialized true;
* original SetEnableCaptures(false) executes on the registered
  object and produces both manager flags false; duplicate creation
  is rejected.
Independent source/original-token oracle passes; 154 exact binary
symbols and 178 pinned native ranges. Reproduce with
tests/wotc_shell_actor_runtime_actual.cpp and
tools/inspect_shell_actor_runtime.py. Still not a globally initialized
engine, full UWorld SpawnActor implementation, actual Shell Running
activation, GRI callback or interactive menu.

### Pending source-backed XComShellGRI registered lifecycle

After the environment actor, the same portable world registry now
allocates the exact XComShellGRI type, with 39 inherited tagged
defaults, the inherited ReplicationInfo empty Components array, null
collision component, and the same bounded noncolliding path. Original
default data includes 120-second multiplayer turns and 10000 squad
cost; no configuration values invented. With the actual no-owner
seven-omitted-argument Spawn site and a declared standalone/no-mutator
scope, the portable runtime enters the original inherited actor
PreBeginPlay branch and actual PostBeginPlay super chain:
XComShellGRI -> XComGameReplicationInfo -> Engine.GameReplicationInfo.
The first conditional is the client-only branch (NetMode == 3);
standalone skips it, then actual WorldInfo.GRI = self is executed
before the first actor iterator.

The independent read-only source oracle confirms actual cooked roster
class ancestry (including mixed exported package anchors), 0 matching
PlayerReplicationInfo objects, and the original DynamicActors native
declaration 313, with exact stored PC 81 of the 194-byte base callback.
The world registry now has 216 roster slots (214 cooked + environment
manager + pending GRI), portable GRI handle 216, level outer 2,
no owner, WorldInfo binding 3. It deliberately suspends at the native
iterator before treating GRI PostBeginPlay as successful, rather than
substituting a generic native-global iterator. Explicit rollback
invalidates the handle, removes the class bucket and world-GRI
assignment and restores 215 roster slots. No GameInfo public GRI
pointer, ReceivedGameClass callback or local player is published.

Next genuine dependencies: qualify DynamicActors iterator against
world level boundaries and component/actor filtering, then the
remaining team enumeration condition. The XComGameReplicationInfo
overridden PostBeginPlay executes actual nontrivial sound-manager
creation and initialization before the caller's Spawn returns. Its
class defaults select XComTacticalSoundManager for this GRI; actual
PreBeginPlay comprises 487 stored bytes and original global audio
system routing, unlike the environment manager's inherited simple
branch. No sound was played and no soundtrack was fetched.
ReceivedGameClass must follow the completed spawn + GameClass
assignment, never run pre-emptively. Independently verified inherited
callback sizes: Engine.GameReplicationInfo 52 stored bytes,
XComGameReplicationInfo 428, XComTacticalGRI 373; the first base
callback uses LocalPlayerControllers, so real bound local-player
registration is required before its native iterator can be qualified.
This is portable source-backed lifecycle execution, not the original
engine ABI or a working native main menu.

### Complete actual base GRI postplay and first nested sound lifecycle

The previous iterator stop has now advanced. Exact native
AActor::execDynamicActors at 0x101000ab0 and its world/level iterator
helper 0x100409990 are independently pinned. The original helper reads
GWorld's native level array, dynamic actor start index, level status,
and actor roster, rejecting null/deleted objects; the wrapper applies
the class ancestry/interface filter and iterator end/skip control flow.
This implementation admits only the explicit single source-level
scope with *zero* matching actors even in the unfiltered roster
superset: the original PRI and TeamInfo iterator bodies therefore both
run zero times regardless of original filtering state. A nonempty
candidate roster is refused; general multi-level iteration is not
claimed. Both source iterator envelopes, class operands, native token
313, exact original skip targets 166 and 278, skipped AddPRI and
SetTeam operands and complete return are checked. In this declared
scope Engine.GameReplicationInfo.PostBeginPlay completes.

The original XComGameReplicationInfo.PostBeginPlay next Spawn uses
its inherited SoundManagerClassToSpawn and Self owner; actual
XComShellGRI CDO selects XComTacticalSoundManager. The portable
registry allocates the actual source-backed actor with 33 inherited
tags, inserts the owner child link and checks the inherited Actor
PreBeginPlay branch (not the full override). The original sound
PreBeginPlay initializes Index to zero and compares it with the
actual ten authored WiseSoundBankNames references; the native signed
Less_IntInt declaration 150, native signed comparison and array count
read are independently verified. Its initial branch is true and
reaches the first actual global content-manager context lookup at
stored PC 29 in the 487-byte override. No bank audio data has been
decoded, reconstructed, played or fetched. No fake content manager
or audio device is created. The exact typed cast to
XComGame.XComContentManager and original Engine.GetEngine operands
are checked, then the pending lifecycle stops before the native
global lookup.

ARM64 independent actual-source oracle receipt: registered GRI handle
216, sound handle 217, actual level outer 2 and GRI owner 216;
217 roster slots at the pending boundary. Both handles invalidate on
explicit rollback, owner link and both class entries disappear, and
the source world returns to the completed environment-manager state
(215 roster slots). 157 exact native export-trie symbols and 182
pinned installed native ranges verified. The genuine next gate is the
Engine singleton and XComContentManager source-backed ownership and
resource lookup lifecycle, then the remaining sound PostBeginPlay
and Init chain. GameInfo.GameReplicationInfo, GameClass,
ReceivedGameClass and real local player remain unpublished.

### Actual engine singleton boot prefix and content metadata closure

The source-backed engine bootstrap now independently resolves the
installed BaseEngine.ini Engine.GameEngine and DefaultEngine.ini
XComGame.XComEngine override (declared installed defaults, not a live
221-mod merged config). Original FEngineLoop::Init loads
engine-ini:Engine.Engine.GameEngine, obtains native transient package,
calls StaticConstructObject with that outer, then assigns GEngine;
the actual UXComEngine virtual Init slot +0x398 and native GetEngine
singleton wrapper are independently pinned. Since Core.Package's
script CDO is absent, native Transient is an explicit already-existing
scope identity, not an invented script CDO. The portable registry
constructs the actual XComEngine class/default (119595/119596, 141
inherited tags) under that scope and publishes a pending engine handle.
Original XComEngine::Init tests the declared no-AutoTest branch, then
constructs the actual RedScreenManager class (4487/4488, empty CDO)
with engine as outer and sets bit0 at +0x60. The original native
FName::StaticInit hardcodes ScriptWarning at index769, initial native
flags zero, and the native RedScreen path sets
0x100000000000 on this exact FNameEntry using SetFlags OR.
The portable registry executes that bounded name-flag update.

Next real native Engine initializer instruction is GetARandomSeed,
followed by SetRandomSeeds and intervening original manager
callbacks. It needs actual CDO fixed-seed field and host counter
semantics; not substituted with a guessed seed or advanced through
unknown callbacks. Engine remains pending. Actual GetEngine returns
this registered portable object; GetContentManager virtual wrapper
is pinned to UXComEngine's +0xcd8 read and returns null until the
original allocation is reached. The source content construction plan
resolves exact XComContentManager class/actual ContentManager pointer
property, engine-owned outer, CDO 97301 with 18 tags, and the original
later native StaticConstructObject / store +0xcd8 / Init sequence.
It is an explicitly unallocated candidate; no content pointer is
published early. Rollback clears both handles and ScriptWarning flags,
and invalidates the generation before reuse.

Actual ContentManager CDO includes 11 loading-event path references.
All 11 seek-free package filenames are present. Initially, three
Kraken 8c06 headers resolved exact Engine.AkEvent exports and eight
tiny internal flag8 packages were blocked by 8c02 (LZB16) framing.
Cross-agent local decoder qualification independently byte-compared
all eight (9,866 decoded header-block bytes) with the installed
x86 Oodle 2.5.0 reference, retaining the private sandboxed decoder
contract; no protected audio data was played, fetched or reconstructed.
With that verified decoder the metadata-only oracle now resolves
10 exact package-root/Engine.AkEvent exports plus one exact seek-free
import (-3, SoundBinks_X2031_BroadcastTheTruth.X2_031_BroadcastTheTruth)
to unique startup.upk provider export 204, package root export 1006,
header SHA 6157db9e5a2e2419ffeb9abdb5c903a4f26f69767adc0d843d8bc4ad54ca851a.
All 11/11 actual event resource headers qualified, zero refused and
zero ambiguous (one shared startup provider). Native ContentManager
Init config tag registry, event-object loading/rooting, subsequent
color palette/resource calls and later sound PreBeginPlay callback
still need original semantics. No fake audio device or bank loading
success is supplied.

ARM64 actual independent source receipt:
E 119595 119596 141 2 1 4487 4488 3 2 1 97300 97301 18 11 0
N 769 ScriptWarning 17592186044416
CONTENT_HEADER 11 11 {} 0 shared 1
174 exact original export-trie symbols / 197 pinned installed ranges.
The live original Engine, globally initialized world, published GRI
ReceivedGameClass and playable main menu are not yet reached.

### Actual seed, name-list, localization and local analytics startup callbacks

Continued the original XComEngine::Init prefix rather than assuming
its intermediate native dependencies succeeded. Original UEngine
GetARandomSeed reads the base UEngine CDO m_iSeedOverride +0xa14;
actual adjacent SyncSeed/LastInit/LoadSeed native member addresses
and getter/setter routines, source int declarations and non-config
flags are verified. All four are absent from the actual base CDO and
the earlier verified native constructor zero-fill applies. Original
zero-override branch increments request count and takes low32 of
QueryPerformanceCounter, whose installed platform routine reaches
mach_absolute_time with pause-correction state; the declared cold
startup has zero correction. The native ARM64 probe supplies its real
host tick (not a fabricated seed), verifies low32 and a non-mutating
independent first macdoze RNG recurrence. Actual SetRandomSeeds copies
that value to portable GSRand, macdoze private state, live engine
SyncSeed and base CDO LastInitSeed; no process-global production RNG
is changed. FIXEDSEED would force zero, not used on the actual probe.

Original UNameList::InitializeNameLists native constructor/iteration
dispatch is pinned. In the explicit three-source-package class scope
only Engine.NameList and XComGame.XComNameList occur. Both concrete
source class flags and empty CDOs verified. Independent scan of the
actual installed base config and English localization scope (266
files / 9,860,537 bytes) finds no NameListConfig key (case-insensitive
ANSI and UTF-16LE). No generated/mod/user config inference is made.
The portable registry constructs both source-derived objects under
Transient, executes exact 3-byte base OnEngineInit return and exact
56-byte derived empty-array loop branch/return; no names synthesized.
Handles 4 and 5. This is a complete callback in the admitted source
scope, not a generalized live native class registry.

Full original XComEngine.BuildLocalization 277-byte event now
executes, validating every new class/self/optional operand, exact
localization field target and pointer-array item append. Native
execNew direct source branch and DynArrayAddItem are independently
pinned; this declared cold/no-remap context never claims a live
mod-remap implementation. Actual source-derived engine-owned objects
are context handle 6 and six tag classes handles 7-12 with their
actual inherited CDO strings and ordered context array:
XGParam, Bullet, Obj, Ability, Metric, Photobooth. Engine field links
are registered. Callback reaches original void return.

Original next native allocations construct actual X2EventManager
handle 13 (one source tag) and UAnalyticsManager handle 14 (one
source tag), both under Engine. Native event manager getter and
Analytics::Init vtable call are independently pinned. That Init's
first helper **BuildFiraxisMetricsSet** is local, not a telemetry
transmission. A private bounded reader derives the 351 exact compiled
metric literal keys from the native BSS initializer's 351 consecutive
constructor sites, and original native local filter insert loop. A
separate independent oracle checks the ordered key digest
2cc5cb83bc4e1ddeb51735fc28b63ba677c7e21e5913e1903d1b7eb3c27ffd72;
all 351 unique even case-folded. The same exact installed binary
constructs 40 event/delegate pairs; 40 appear in the original source
AnalyticsManager, 39 distinct delegate names and 40 distinct event
names. The source CDO is the listener, delegate object and source
filter are null, mode1/priority50, actual registration category.
Original EventManager::RegisterForEvent native empty/new-record path
and duplicate lookup/write semantics are pinned. The portable empty
registry registers all exact 40 records without firing any event,
sending telemetry, obtaining account information, or touching
external services. Complete local callback result:
Y 351 40 1 9507585116056070540
Native independent full registry fingerprint matches; no live
original ABI/event execution claimed. Full rollback invalidates
portable handles/generation and all local state.

ARM64 actual independent source test PASS, all 11 existing content
metadata/header references remain qualified, and original binary
proof now covers 200 exact export-trie symbols and 221 pinned
ranges. Next real original callback is X2AchievementTracker::Init
after its source allocation, followed by CardManager and
XComAISpawnManager native setup, before content manager publication.
Achievement/platform interactions must not be fired or fabricated.
Engine GetContentManager still returns null; no initialized original
engine, content object, GRI GameClass or interactive main menu yet.

### Actual achievement listener checkpoint (source-only, no event dispatch)

The original Engine constructs X2AchievementTracker (class 66152 / CDO 66153, one default tag) with engine as Outer at native d462f0, stores +d78, and calls virtual +298 (8e9030). The portable handle is 15. The exact native Init registers 21 source-bound listener delegates on its own CDO, mode 1, priority 50 except KillMail at 45. Eleven event names overlap Analytics; the separate listener identity is retained. Local registration only: nothing is fired, uploaded, or submitted. No claim of full native listener ordering, live game state, or achievement progress. Independent actual executable literal scan and package source method lookup agree with the ARM64 witness: J 15 66152 1 21 11 65840 478 13445678562055965461. Original source OnInit function 65840 is 478 stored/682 expanded bytes; b7b180 UObject::ProcessEvent invocation is reached but not executed by this bounded port. Its source callback must succeed before the tracker global assignment and subsequent CardManager, configured SpawnManager load and ContentManager publication. Content remains null. Original native proof 205 exact symbols and 222 pinned ranges PASS. Actual ARM64 source/actor runtime oracle PASS; no original install modification.

### Executed cold achievement OnInit, CardManager, actual spawn archetype, and ContentManager publication

The exact original 478-byte OnInit script now reaches its return in declared source-only cold startup. Its original 201-byte SetTime helper is decoded with field/argument identities and native signed add/multiply/greater/float-cast semantics, including the validated but unexecuted month-overflow branch. Source CDO and installed defaultgamedata.ini agree on 1 March 2035; dates are March 1, June 1, July 15 and July 31 at midnight, and the original seven unit group names are appended to the cleared array. The native GetProfileSettings getter at d4de00 reads XComEngine +d08, omitted in the source CDO and still unset in the admitted cold sequence. The actual null inequality branches past the profile mutation; no user's profile was read. The portable tracker global is published only after returning. The following real X2CardManager class 75700 / CDO 75701 is allocated with engine outer, handle 16, no default tags.

Actual [EngineInit] SpawnManagerArchetypePathName equals XComSpawnManager.SpawnManager. The 1,911-byte installed seek-free package's independently validated header SHA256 is 29ae6920f5c2c56e9a83c4b6555f01d1b6c94b773ab8f91ec8b7426210749d9c. Root package export5, manager export7, class115260/CDO115261, correct zero-archetype class-CDO fallback versus explicit three nested curve archetype imports. Root manager handle18 with actual package owner17; curve child handles are registered under that manager. Exact seven tagged overlays, two leader bump records, source-bound distribution references, finite tagged curve and lookup arrays: curve1 4 points/63 samples, curve2 9/102, curve3 inherits two source CDO points from export162994 (no own overrides/lookup array). This is genuine serialized asset/ownership decoding, not tactical AI evaluation or a substitute native ABI. Fingerprint for the four actual serialized object payloads: 14639544215043009582. Original configured StaticLoadObject branch and subsequent Native class cast are pinned. ContentManager now allocated and published to portable Engine at handle22, class97300/CDO97301, 18 inherited tags. Engine is not complete.

ContentManager::Init admits installed empty Content.GameContentTags source section and matching eleven authored LoadingMovieAudioEventPaths (source CDO and defaultcontent.ini). Native pre/post GC callback slot9 registrations preserved without firing. First exact movie event metadata: SoundBinks_X2001_Intro.X2_001_Intro, package export5, event export3 (68 bytes), RequiredBank export1 and RequiredBankAlt export2 (each 12 bytes of object metadata, no payload media). The actual Engine.AkBank class CDO has AutoLoad=true, neither object overrides it. Original UAkBank::PostLoad invokes native Load, checking the true Engine sound state and native device Get/LoadBank before returning. No bank file, audio playback, protected audio extraction/reconstruction, or successful load was substituted. Therefore the first exact native audio-device/bank post-load is still the blocker; no event is rooted yet and the original BuildPerkPackageCache/remaining ContentManager Init and GRI path haven't completed. ARM64 complete source/native oracle passed: K, C, I, H, B receipts, original binary 228 exact exports/240 pinned ranges. Original user profile/game/audio files unchanged, source-only scope not live mod configuration.
