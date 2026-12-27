# Claude handover for XCOM 2 Intel Mac performance

Claude, take temporary ownership of Intel performance on the Feral Mac version of War of the Chosen. Investigate startup, mission loading and frame stalls together. Keep all 221 mods, the current visual settings and the original campaign intact.

Codex owns the [native Metal menu](native-menu-plan.md), the stock reference and Switch research. Coordinate timing windows with Codex. Keep heavy builds and GPU tests idle during measurements. Leave the native worktree and `Sources/` alone.

## Start here

The private scratch root is `/Volumes/Games/BuildScratch/XCOM2/`. These records reflect 27 December 2026. Check for newer receipts before a run.

| Location under the scratch root | Purpose |
| --- | --- |
| `IntelRenderLaunch-20261227/source/` | Separate Git repository at `18c7b39`. Start with `README.md` lines 57–77. The later trial notes supersede the earlier instructions. |
| `IntelRenderLaunch-20261227/Trials/` | Isolated profiles, launch markers, rollback receipts and frame captures. |
| `IntelRenderLaunch-20261227/receipts/` | Shader filter audit, sample counts and test results. |
| `PerformancePatch-20261227/` | Original control, resource patch, profile logs and `receipt.json`. |
| `LengthFilter-20261227/engine-markers.json` | Comparable engine markers. They exclude a reliable menu-ready time. |

**First task.** Verify the two executable hashes and the available saves. Prepare a fresh equivalent of trial 05 for comparison with 07. Check whether a copied strategy save exists immediately before a mission. If it does not, continue startup and frame tests.

**Do not use `Trials/Baseline`.** It contains EqualASCII. Trial 01 crashed after 26.52 seconds before the engine log opened. The cause remains unknown. Retire 01–03 and capture helper 04. Skip 06 because startup movies are already off.

## Three controls

Use separate homes from the same snapshot. Short hashes identify variants below. Verify the full SHA-256 values in the receipts before launch.

| Variant | Executable | Shader policy | Correct source |
| --- | --- | --- | --- |
| A | Unmodified Feral `850bd43e` | Original | `PerformancePatch-20261227/Baseline` |
| B | RequestResources only `660f9025` | Original | `PerformancePatch-20261227/Patched`, equivalent to trial 05 |
| C | Same as B | Warm only pipelines with recorded creation time ≥20 ms | Trial 07, `RollbackShaderFilter20ms` |

Trial 05 exited normally. Its profile has already run. Trial 07 passed staging checks but had no launch marker at handover. Trial 08 accepts only the verified B and C paths. Verify new target paths before capture. Do not remove `started.json` or weaken a guard to reuse a profile.

The existing launchers check the Turn 2 save hash. Use a separate verified profile pair and matching receipts for the strategy save. Keep the Turn 2 profiles available for frame comparisons.

Review `rollback_control.py`, `rollback_shader_filter.py` and `capture_stable.py` in the Intel repository. The launchers can start the game. Use the existing preflight mode for setup checks. Preserve the private home, sandbox, benchmark lock, disk space checks and original file verification.

## What to measure

| Question | Comparison | Record |
| --- | --- | --- |
| Does the filter reduce startup? | B against C | Launch to the first input that moves menu focus. Exclude player idle time. |
| Does the resource patch help? | A against B | Mission confirmation to first controllable turn from the same pre-mission strategy save. |
| Does deferred compilation cause stutter? | B against C | Identical first and warm camera views on the copied Campaign 46, Mission 30, Turn 2 save. |

1. Verify build 5185290, mod order, save hash, settings, shader cache state and actual drawable dimensions. The target is 3440 × 1440.
2. Run one game at a time. Rotate the first three rounds through ABC, BCA and CAB. Separate cold and warm results.
3. Use separate diagnostic runs for Instruments. Attach only to the verified, user-started process with the existing confirmation.
4. Record 30 seconds at a fixed camera position. Repeat after warmup. Add a camera path only if reproducible.
5. Use actual presentation timestamps with `frame_metrics.py`. Report FPS, p50, p95 and p99 frame intervals, and gaps over 33.3 and 50 ms.
6. Verify normal exit, original file hashes and visual parity. Check squad, equipment, first input and missing resources.

If C wins and B does not, test the filter alone on a fresh copy of A. Verify a separate A trace before claiming an FPS improvement over retail.

## Evidence and limits

- In the [matched tactical reload](mod-performance.md#L58), map time fell from 9.91 to 8.67 seconds. Movie time fell from 37.2 to 34.3 seconds. A later B run recorded 10.34 and 38.0 seconds. Do not add the timers or claim a repeatable improvement.
- The [upstream benchmark](https://github.com/Tartam560/xcom2-wotc-requestresources-fix#reproduce-the-benchmark) starts before mission launch. A Turn 2 reload misses that transition.
- The filter selects 1,413 of 5,426 cached pipelines. This count cannot predict seconds saved. The existing samples show OpenGL calls waiting on Metal pipeline compilation. No verified frame trace exists yet.
- The polling experiment cut targeted polls by about 89% but gave mixed elapsed times. Defer allocator, string and file cache changes until traces show a repeatable cost.

## Report back

Allow 60–100 minutes of attended Mac time for the first nine launches and two capture sessions, excluding setup. Allow 1–3 working days for repeats and analysis.

Return a short table with the build, scene, save, cache state, paired measurements, spread, exit status and local receipt paths. Mark each candidate **keep**, **reject** or **inconclusive**. Report any crash or integrity failure immediately. Keep the original game untouched even if a candidate wins.

Use local tools for repetitive checks. Keep large logs and all game material private. Do not schedule model work overnight. Erik wants to measure usage before agreeing to a daily allowance.
