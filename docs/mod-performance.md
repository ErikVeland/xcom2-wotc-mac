# Mod-heavy baseline and performance gates

The user's actual installed profile is the required reference workload, not an optional stress test. The read-only manifest remains local under ignored build outputs. No asset contents or save files read by the census. No mods disabled, renamed, updated, or reordered. Config bytes are pinned for the test profile. Counts are metadata census, not verified engine runtime load order.

27 Dec 2026: 237 Workshop mod directories, 8,364 files, 19.83 GB logical total. 221 enabled names resolved uniquely to 221 directories, 7,897 files, 19.64 GB. Zero missing names, duplicate active names or ambiguous manifest matches. Feral lowercase mirror: 237 directories, 8,364 symlinks, zero broken or nonlink entries; no duplicated asset bytes. No within-mod case-fold collisions detected. 47 active class-override declarations; 2 candidate base-class overlaps across mods. 31 case-insensitive package-name overlaps across active mods. Overlap is not proof of a conflict; engine resolution and dependency semantics still require tests.

## Required pipelines and design
- Discovery/launch: one filesystem walk and stable, versioned manifest; persisted path/ID index invalidated by source change, workshop update, config/priority/DLC change, locale or schema. Avoid rebuilding lower-case VFS if unchanged. Compare actual win/mac filename and casing, resolve symlink without duplicating files, deterministic original ordering. Baseline cold/warm, report count, stat/syscall/I/O time.
- Dependency graph and config: explicit exact activation and dependency edges, preserve all override candidate order, priority, disabled entries and UE3 config merge operations (+, -, clear, replace). Never guess class conflict winner or deduplicate required instances. Cache resolved config keyed by ordered content hashes; invalidate transitively and correctly when mod order changes. Compare original engine snapshots for all overrides, including all actual overlap candidates and cancellation of changes.
- Name/object/VM lookup: intern names in original casing/reference semantics; O(1) maps of ordered candidates instead of repeated whole-mod scans. Capture UnrealScript events, class overrides, templates, hooks, package resolution, script dispatch and hot loops, avoid repeated reflection/allocations. Retain deterministic order and validate against exact SDK contracts.
- Content/package streaming: build a read-only metadata index, async bounded prefetch of reachable assets, coalesce identical resource requests only if original semantics permit, preserve package ownership and dependency closure; cancellation, backpressure, memory budgets, stable fallback. Verify load order, missing package warnings, output list, first-turn equipment/units and visual match.
- Shader/rendering: persistent device/driver/version/content-keyed PSO cache and selective prewarming of actual material variants, off-main compilation, batch compatible draw calls, retain mod-created meshes/materials/maps/animations; case and shader permutations included. Capture GPU and CPU frame timings at full resolution, no silent quality downgrade.
- Save/load: versioned mod order/digest and package identity, preserve scripts/state, never alter live original save. Snapshot and replay equivalence across campaign and tactical transitions. Mod mismatch should report what is absent instead of silently rewriting save.
- Runtime AI/visualisation/logging: instrument script hooks and duplicated warnings rather than blanket suppression; preserve events, gameplay, scheduling, animation and user mods. Reentrant callbacks, cancellation and dependency changes are part of test suite.
- Renderer/UX parity: 60 FPS at 3440×1440 aspirational, p95 <=16.7 ms, p99 <=33.3 ms where achievable; target both full 221-mod config and synthetic high-water workloads. Real FPS/load improvement only after repeated isolated tests. No vanilla-only claims.

## Original native prototype
12,000 lookups of 7,897 generated metadata keys across 221 generated mods: index returns exactly same ordered candidate vectors as scan, including case aliases, ambiguity, precedence reorder/rebuild and removal. 27 Dec M4 Pro ARM64 scan425.066 ms, index build0.462 ms + lookup0.823 ms; translated x86 scan831.831 ms, build1.036 ms + lookup1.279 ms. This is a synthetic algorithm benchmark, not XCOM runtime FPS or mission loading improvement. Native runtime implementation must first validate resolution against authoritative SDK and installed engine, e.g. duplicate case rules, exact mod precedence and config merging. Keep immutable index and source version stamp; verify hash before reuse.

Census script tools/mod_census.py and fixture test tests/test_mod_census.py read only; sensitive local full manifest excluded from Git.

## Original resource dependency / streaming planner (27 Dec, 02:30 run)

`src/stream_plan.hpp` has an immutable exact-identity catalogue and iterative depth-first dependency closure. An identity includes owner, path and revision; two mods claiming the same package name are not implicitly merged. The caller must supply authoritative resource identities, dependency order and proof that duplicate exact requests may coalesce. The planner rejects missing or duplicate exact identities, reachable cycles, invalid budgets or assets exceeding the per-batch byte budget before returning partial work. It emits deterministic dependency-safe batches (earlier batches must finish before later ones start), with byte and operation limits and an owning-queue generation gate to reject stale completions after invalidation. It does not claim to implement a UE3 package reader, actual asynchronous I/O, residency budgets or cancellation of submitted GPU work.

Synthetic 221-mod/7,897-file fixture plus two overlapping-name claims: 7,899 exact identities, 248 batches, maximum 64 MiB / 32 operations each, deterministic output and dependency ordering verified. Separate tests cover missing dependencies, graph cycles, duplicate identities, oversize/zero budget, order, repeated roots, stale generations and a 7,897-element deep dependency chain without recursion. ARM64 local catalogue+plan 0.959 ms, translated x86_64 2.090 ms (one observed synthetic run; no physical asset read or real mission runtime inference).

```sh
xcrun clang++ -std=c++20 -O2 -Wall -Wextra -Werror -arch arm64 tests/stream_plan.cpp -o build/stream_plan-arm64
build/stream_plan-arm64
xcrun clang++ -std=c++20 -O2 -Wall -Wextra -Werror -arch x86_64 tests/stream_plan.cpp -o build/stream_plan-x86_64
arch -x86_64 build/stream_plan-x86_64
```

No installed WotC SDK manifest (602410) or SDK folder found in the inspected Games Steam library. No download or entitlement assumption. The public SDK interface inventory is still a necessary next step. This planner is intentionally contract-agnostic until SDK and engine behaviour can be validated.

## Actual patched desktop run: 27 December, 11:22 AEST

Erik tested the isolated Intel patch and reported no meaningful improvement to menu or saved-game loading. The private patched run opened and closed normally from 11:22:30 to 11:26:22. Source executable and game data remain separate. There is no completed controlled baseline with the same save, warm/cold state and installed profile, so no speedup is asserted.

Observed existing engine log timestamps (seconds in its internal clock, not menu-ready measurements):

| Event | Time |
|---|---:|
| First engine log | 19.75 |
| End of DLC discovery (242 checks, including workshop entries; not equivalent to active mod count) | 23.48 |
| OnlineEventMgr (reported save wait 0) | 58.38 |
| Four related Ninjato/VortexNinjato template warnings, missing SilentTakedown ability | 111.70 |
| OnlineEventMgr (reported save wait 0) | 111.83 |
| Plot_CSH_Stronghold_TLE FileIO/Map report (9.96 seconds) | 136.85 |
| Loading movie time reported 34.3 seconds | 146.28 |
| Game log closed | 247.65 |

Discovery took 3.73 seconds; the following 34.90-second unlogged interval is the startup priority. Another 53.32 seconds between two engine messages includes unknown work and potential player time; it is not attributable to any one subsystem. The 34.3-second movie is real, not a measure of the entire saved-game load. The four template warnings indicate a compatibility lead, not evidence of the primary performance bottleneck. An older original run has a different configuration/date and a 51.12-second comparable unlogged interval; no valid A/B conclusion. Existing original launch log for 00:48 is truncated and cannot establish menu-ready time. Do not disable mods, delete caches, change saves or claim graphics improvements from this.

The 31-byte tactical request-resource patch does not address the startup observations. New private diagnostic wrappers `Profile Patched.command` and `Profile Baseline.command` use the original isolated runner, then opt-in to 2-second 10ms stack snapshots at 8,25,45,65,85,105,125,145,165,185,210 seconds for only its exact direct child/executable; no sudo or global environment modification. A failed identity check or unavailable sample terminates sampling. Test validated exact path/parent negative cases and an actual disposable /bin/sleep child produced a sample; actual game profiling not yet run. Results are private, not performance benchmark timings. No forced new game launch. Record real load timings, compare call stacks and leave speculative patches alone until root cause is measured. Continue original bounded native logical-to-physical compressed package reader work for all active mod formats in parallel.

## User-operated matched late-game A/B (27 Dec, 11:35–11:45 AEST)

Both actual desktop runs completed normally with the requested second-most-recent save, Campaign 46 Mission 30 Turn 2; SHA-256 a87b5760bf9ebf5307386362f54ae134ea27527a6edd8963489c3e9c4e818a71 in both copies and original before/after. Initial INI sets matched. Both complete logs list 242 DLC checks including Workshop discovery and the same map Plot_CSH_Stronghold_TLE. Original game/save not modified. Runs were serial with identical 2s/10ms scheduled stack snapshots (11 baseline, 9 patched). First partial shell runs were stopped too early and are not valid interactive performance observations.

| Engine-reported metric | Baseline | Patched |
|---|---:|---:|
| First log (internal clock) | 21.34s | 23.36s |
| End DLC discovery | 26.31s | 29.04s |
| First OnlineEventMgr checkpoint (wait 0) | 65.43s | 67.20s |
| Reported Plot_CSH_Stronghold_TLE map time | 9.91s | 8.67s |
| Reported loading movie | 37.2s | 34.3s |

Baseline launch 11:35:58, player confirmed menu 11:37:57 (~119s; conversational timing). Patched launch 11:42:05, player confirmed both menu and tactical view then closed normally at 11:45:04; menu-ready time not separately recorded. No click-to-controllable timings, no valid comparison of total run duration, no cold-cache guarantee or statistical significance. Map metric improved 1.24s (12.5%); movie 2.9s (7.8%). First save-manager checkpoint 1.77s slower. These are subphase timings only, not overall speed gains.

The engine thread is **WinMain**, distinct from macOS main AppKit event loop. Both runs show nearly identical ASLR-relative WinMain call chains at 8s/25s/65s/85s; e.g. 85s both repeatedly traverse 0xb71030, 0xb72a79, 0xb73361, 0xb72de9, 0xd720e1, 0xd71891. Inspect the pinned retail x86 executable with llvm-objdump address range (no --macho switch, which ignored address range). At 0x100b71000–0x100b71037 actual code reads one byte from a stream, advances its pointer, indexes a 16-byte dispatch table, makes an indirect member-function call, and loops until token 0x04. The recurrent 0xb71030 is the return point. 0xb72a79 follows another byte-indexed indirect dispatch call; 0xb73361 follows the call to 0xb70ec0. This is concrete bytecode-dispatch-like work, consistent with a script interpreter; do not treat nearest exported symbol (InternalConstructor) as true function name, assert exact opcode semantics, or infer per-token frequency. No modification is proposed without behavioral fixtures.

At 65s and 105s both reports have active OpenGLMT dispatch queues containing engine frames; AppleMetalOpenGLRenderer present. This is direct evidence of OpenGL execution in the desktop game, not proof of a GPU bottleneck or exclusively OpenGL renderer. Both allocate ~4.3GB by 85s and ~10–11GB at 105s (baseline 10.4GB, patched 11.4GB), then the tested tactical patched view reached 14.2GB at 145s. Baseline's user interacted later, so not an equivalent memory phase. Both report four identical missing SilentTakedown/Ninjato warnings and zero save-manager waits; do not remove mods on basis of warnings alone.

Next work: (1) native bounded logical-to-physical package I/O and cache with exact mod support, (2) original portable bytecode VM contract inventory against source-backed script/native declarations, independent bytecode dispatch and object-reference fixtures with strict unsupported-opcode failure, (3) use real per-phase tiled renderer traces and shader asset pipeline on native Metal/MetalFX. The previous 31-byte tactical request-resource patch is a narrow candidate, no further blind executable tuning. Private exact run reports retained under PerformancePatch-20261227/Profiles/Baseline-20261227-113557 and Patched-20261227-114205.
