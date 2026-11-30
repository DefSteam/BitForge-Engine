# BitForge Engine foundation progress

## Repository and checkpoints

- `master` tracks the BitForge fork at `git@github.com:DefSteam/BitForge-Engine.git`. The Wicked Engine `upstream` remote is retained. Push checkpoints to `origin/master`.
- `25e3549` is the unmodified baseline. `873d960` established the foundation. `4d6203f` finished the Linux build options and recorded early validation. `61f69a2` and `50c4da2` recorded the prior audit.
- Preserve the user-provided untracked `instructions.txt` and ignored build artifacts. Upstream MIT and third-party notices, sample scripts and models were checked against the baseline.

## Milestones

| Instruction | Status | Evidence |
| --- | --- | --- |
| Baseline and repository review | Completed | Unmodified Linux SDL2 Development build and Vulkan smoke. Matched three runs each of the baseline and BitForge on the same scene and settings. |
| Branding and attribution | Completed | BitForge Engine and BitForge Editor names, Bitmark Systems attribution, neutral assets, build outputs, examples and platform metadata. The resumed audit updated remaining sample labels. |
| C++20 and Linux build | Completed | SDL3 preferred, SDL2 fallback, static and optional shared builds, IPO, ASan+UBSan, independent exception policies. Rebuilt the shared engine and reran CTest 2/2 in the IPO tree. |
| Gameplay foundation | Completed | `wiGameplay.h/.cpp` provides runtime handles, lifecycle and a native registry on Scene ECS. The resumed audit closed registration validation bypasses and added focused test cases. |
| Scripting and coordinate audit | Completed | Foundation document records integration interfaces, threading, target coordinates, migration boundaries and Debug/Development/Release scripting separation. |
| Final regression and benchmarks | Completed with reported limits | Both focused tests passed after rebuilding SDL3 Development, SDL2 Development, SDL3 Release and SDL3 sanitizer Debug. Release physics passed 4/4. OBJ importer returned 1 object, 1 mesh and 36 indices. |
| Documentation and checkpoint | Completed | README and foundation report cover build options, final verification, matched timing and memory, unresolved shutdown diagnostics, and future scripting boundaries. This checkpoint contains the final audit. |

## Reproduction and outstanding issues

- Run `cmake --build <tree> --target BitForgeEditorTarget GameplayFoundationTest CustomShaderLifecycleTest`, then `ctest --test-dir <tree> --output-on-failure`. Development, SDL2, Release and sanitizer Debug used `Build`, `Build/SDL2`, `Build/Release` and `Build/Debug`, respectively. Recovered CMake 3.31.6 from the path recorded in the existing cache.
- Debug editor smoke exposed an upstream null pointer passed to a zero-length soft body upload. The fix passed a native Wayland smoke with UBSan set to halt on error. The full editor reported shutdown leaks with LeakSanitizer enabled. Both focused tests passed with leak detection enabled.
- Investigated an intermittent X11 exit abort. The unmodified SDL2 baseline and the fork reproduced it. A backtrace reached NVIDIA GLX. SDL3 Development and Release completed native Wayland smoke checks with exit status 0.
- See `Content/Documentation/BitForge-Foundation.md` for the benchmark method and results, smoke evidence, non-Linux platform limits and deferred architecture work.

# Phase 3 · BitForge Scripting

The Phase 3 instructions supersede the earlier foundation-only scope after commit `3806f8a`. The previous progress log above is preserved in full. The supplied specification and VeyraUI reference tree are present in the working directory.

## Baseline and integration inventory

| Area | Repository evidence and next integration point |
| --- | --- |
| Scene, object and ECS | `wiScene.cpp` owns scene update, entity creation, removal and serialization. `wiGameplay.h/.cpp` adapts scene entities to generation-checked handles and synchronous lifecycle events. Extend the existing registry and scene update boundary before introducing script-defined types. |
| Reflection and ownership | `TypeRegistry` freezes after registration. Current callable descriptors are boolean-returning scene/entity function pointers and properties expose floats. `ActorComponent` lives in a dense ECS manager. Retain handles across calls and reacquire component storage on the owner thread. Typed signatures, reference ownership and script storage are pending. |
| Assets | `wiResourceManager.cpp` maps known extensions to resources, tracks live assets and embeds retained bytes in archives. Its script path is Lua-specific. The Phase 3 authoring index resolves stable IDs to graph source snapshots. Engine resource references and scene serialization still need an adapter. |
| Jobs and lifecycle | `wiApplication.cpp`, `wiRenderPath3D.cpp`, and `wiScene.cpp` host the frame and scene lifecycle. `wiJobSystem.h` exposes the existing worker pool. Queue publication at an engine-owned safe point and keep engine callbacks on the update thread. |
| Editor, graphics and input | `Editor.cpp` maintains per-scene archive-backed history and scene tabs. `main_SDL3.cpp` feeds SDL events into `wiInput`. The renderer exposes backend-independent primitives through `wiGraphicsDevice.h`. No tracked VeyraUI integration or isolated BitForge play session was found. The root VeyraUI tree is an untracked reference. Phase 3 still needs an owned UI integration, transaction adapter and session lifecycle. |
| Lua and packaging | `wiLua.cpp` and `wiScene_BindLua.cpp` remain in use, and `Samples/Template_Linux` provides a native application entry point. The root CMake build provides static/shared engine options and Debug, Development and Release configurations. No project cook or scripting-native game package target exists yet. |
| Compile flags and ABI | C++20. Legacy engine targets opt out of C++ exceptions with `bitforge_disable_exceptions`. The new host library/CLI opt in with `bitforge_enable_exceptions`. Engine boundaries still require a typed non-unwinding adapter. RTTI is off by default and the Linux libstdc++ ABI is selected centrally. Optional shared engine linking was validated during the foundation phase. No script ABI or native patch loader exists yet. |

## Ordered work packages

| # | Package | Status and evidence |
| --- | --- | --- |
| 1 | Graph source and assets | In progress. Versioned source, project and independent layout files, canonical writer, v1 migration, project asset indexing and CLI are implemented and tested. Engine asset references and scene serialization are pending. |
| 2 | Compiler core | Pending. Define primitive operation semantics, semantic IR, CFG IR and source mapping. |
| 3 | Debug VM | Pending. Include verified bytecode and typed bindings to real engine operations. |
| 4 | Native backend | Pending. Generate C++20, build with external toolchain and link a native-only package. |
| 5 | Hybrid execution | Pending. Integrate manual compile and bytecode-to-native activation with play sessions. |
| 6 | Patch lifecycle | Pending. Verify generation and ABI, track module lifetime, stop play on failure and clean patches. |
| 7 | Graph editor | Pending. Integrate VeyraUI chrome and engine-rendered canvas with real graph assets and undo/redo. |
| 8 | Object and type system | Pending. Extend existing ownership, lifecycle and reflection. |
| 9 | Advanced language | Pending. Verify both backends. |
| 10 | Concurrency | Pending. Use existing engine job scheduling and cancellation boundaries. |
| 11 | Structural reload | Pending. Migrate compatible fields after quiescence and reject unsafe changes. |
| 12 | Debugging and tooling | Pending. Share source maps across backends. |
| 13 | Hardening and performance | Pending. Include differential, sanitizer, release closure and large-graph measurements. |
| 14 | Engine integration and portability | Pending. Verify complete editor, engine and package workflow on available targets. |

## First source checkpoint

- Kept graph records separate from layout and made all asset-local IDs nonzero unsigned 64-bit values. Edges identify pins by ID. Ordered maps and sorted edges canonicalize the currently unordered record types. Future order-sensitive data, such as function parameter order, requires explicit semantic positions.
- Snapshots are structural. Source validation catches malformed syntax, duplicate IDs, dangling same-graph edges, direction violations and multiple connections to single-link pins. The compiler will own type checking, missing inputs, control flow and semantic validation.
- The CLI uses one project description, `.bfproj`, with `.bf` logic and optional `.bflayout` position records. The v1 prototype source implicitly identifies a class. Schema v2 explicitly distinguishes classes from libraries. Unknown versions fail on read. Canonicalization prints to standard output.
- File paths use UTF-8 in project records. The authoring index deduplicates canonical file paths and rejects duplicate asset IDs. The FNV-1a fingerprint is for quick source comparison. A future content-addressed cache must verify full source, dependency and toolchain identity.
- On Linux SDL3 Development and GCC 16, the existing build first passed both foundation tests. `cmake --build Build --target bitforge BitForgeScriptSourceTest --parallel 4` succeeded using the existing CMake 3.31.6 binary. `ctest --test-dir Build --output-on-failure` passed all four tests. The source test checks canonical round trips, layout fingerprint separation, ID persistence, migration, malformed inputs and project discovery.
- The sandboxed baseline editor smoke exited 134 after failing SDL3 Wayland initialization and Vulkan device enumeration. The same preexisting editor passed on desktop Wayland with sandbox restrictions lifted. The Vulkan device was an NVIDIA GeForce RTX 4070 Laptop GPU and device creation took 146 ms. Lua loaded `physics_test.wiscene` as entity 1, skipped 120 updates and sampled the next 300 uncapped frame intervals. This warm-cache run recorded a 4.203 ms median, an 8.409 ms p95, and a 895,112 KiB sampled peak RSS. The editor exited 0. One run establishes a reference for this configuration. Scripting graph performance remains unmeasured.
- `git ls-remote origin refs/heads/master` verified `3806f8a` at the BitForge fork using SSH with the system proxy configuration bypassed via `ssh -F /dev/null -o BatchMode=yes`. The default SSH configuration reported bad ownership or permissions on `/etc/ssh/ssh_config.d/20-systemd-ssh-proxy.conf`. The known Wicked Engine upstream remote remains configured.

Next, lower the sample function into semantic and typed control-flow IR, with source mapping and explicit integer semantics. Introduce typed engine binding descriptors while developing the first executable VM example so the pipeline exercises the actual gameplay registry.
