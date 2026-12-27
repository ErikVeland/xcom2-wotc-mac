# XCOM 2: War of the Chosen — personal Apple silicon research
Private, local-only engineering workbench. No publisher cooperation, public distribution, game executables, game assets, saves, SDK files, credentials or third-party source committed. Original Steam install is read-only.

## Layout
- `intel/` patches and isolated trials for the existing Intel executable. Start with [the findings](docs/intel-findings.md) and [the handover](docs/claude-intel-handover.md).
- `src/`, `tests/`, `tools/` native Metal port research, plus the original Intel patch tools.
- Game files, saves, traces and downloaded reference sources stay out of Git.

## Starting point
- Feral macOS 1.3.2 (215365.40999), Steam build 5185290, Intel-only under Rosetta on Apple M4 Pro (24 GiB RAM).
- 221 configured mods, 3440×1440. Games volume is external USB APFS.
- 71 historical loading-screen records: 31.5 s median, 54 s maximum. Live CPU sample: 10.9 GiB footprint at sampling, 12.5 GiB peak; WinMain spent 380/436 samples waiting on a dispatch semaphore. Actual mission state and FPS not verified because game window capture failed.
- 198 campaign files and 64 configuration files independently hash-verified in local backup; after testing all campaign files remained unchanged.

## Current experiment
The Windows RequestResources fix inspired a Mac-specific hypothesis. Static analysis identifies three callbacks each making a temporary deep copy of a resource-name array before the script call and copying it back afterwards. The original helper allocates and copies UTF-16 strings in each element. The Mac experiment replaces six calls with a 13-byte non-allocating, two-header swap in an otherwise unreachable alignment instruction. 31 byte differences; exact original SHA-256 gate. All existing destructor calls retained.
 
**Experimental only:** synthetic x86 helper passed 10,000 transfer/restore cycles; checked callback growth, independently modified origin, aliasing, unaligned pointers. Fail-closed patcher verified exact six redirects, wrong-hash rejection and unchanged source. Game execution of patched copy has not been validated. No claims about real mission loading gains.

`python3 tools/request_resources_patch.py "/path/to/original"` is dry-run only. No binary is distributed or modified by default. Do not apply to the original Steam app. A separately authorised isolated test with a cloned save and exact build is required.
 
## Roadmap
See docs/native-port.md. Primary goal: source-backed native ARM64 gameplay and modern Metal, preserving full desktop/WotC/mod/save compatibility, with no public release or outreach until Erik explicitly changes scope.

## Native graphics work
See [Metal 4 and MetalFX renderer](docs/metal4-renderer.md) for actual hardware smoke evidence, graphics-call coverage, and fidelity/performance gates.
