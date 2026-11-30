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
| Assets | `wiResourceManager.cpp` maps known extensions to resources, tracks live assets and embeds retained bytes in archives. Its script path is Lua-specific. The Phase 3 authoring index resolves stable IDs to graph source snapshots. The scene archive now retains stable script references. Editor resource browsing still needs an adapter. |
| Jobs and lifecycle | `wiApplication.cpp`, `wiRenderPath3D.cpp`, and `wiScene.cpp` host the frame and scene lifecycle. `wiJobSystem.h` exposes the existing worker pool. Queue publication at an engine-owned safe point and keep engine callbacks on the update thread. |
| Editor, graphics and input | `Editor.cpp` maintains per-scene archive-backed history and scene tabs. `main_SDL3.cpp` feeds SDL events into `wiInput`. The renderer exposes backend-independent primitives through `wiGraphicsDevice.h`. No tracked VeyraUI integration or isolated BitForge play session was found. The root VeyraUI tree is an untracked reference. Phase 3 still needs an owned UI integration, transaction adapter and session lifecycle. |
| Lua and packaging | `wiLua.cpp` and `wiScene_BindLua.cpp` remain in use, and `Samples/Template_Linux` provides a native application entry point. The root CMake build provides static/shared engine options and Debug, Development and Release configurations. No project cook or scripting-native game package target exists yet. |
| Compile flags and ABI | C++20. Legacy engine targets opt out of C++ exceptions with `bitforge_disable_exceptions`. The new host library/CLI opt in with `bitforge_enable_exceptions`. Engine boundaries still require a typed non-unwinding adapter. RTTI is off by default and the Linux libstdc++ ABI is selected centrally. Optional shared engine linking was validated during the foundation phase. No script ABI or native patch loader exists yet. |

## Ordered work packages

| # | Package | Status and evidence |
| --- | --- | --- |
| 1 | Graph source and assets | In progress. Versioned source, project and independent layout files, canonical writer, v1 migration, project asset indexing and CLI are implemented and tested. Scene archives now preserve script asset and lifecycle event IDs. Editor asset registration and engine resource browsing are pending. |
| 2 | Compiler core | In progress. The i32/bool slice resolves typed function signatures, branches, loops, locals and calls into semantic and control-flow IR with source IDs. Other primitive types and broader language semantics are pending. |
| 3 | Debug VM | In progress. Typed, verified register bytecode executes the first language slice, including recursion and the registered actor command. Frame cleanup currently covers scalar storage. |
| 4 | Native backend | In progress. The same IR builds a C++20 headless sample package with direct script calls. General project cooking and graphical game packaging are pending. |
| 5 | Hybrid execution | In progress. Linux Debug session tests demonstrate manual bytecode activation, background C++ compilation, unchanged native functions and mixed native/VM calls. Editor play integration remains pending. |
| 6 | Patch lifecycle | In progress. Linux body patches have a private ABI, generation checks, cancellation, snapshot lifetimes and failure-stop behavior. Persistent cache, dependency closure for structural edits, editor transactions and suspended tasks remain pending. |
| 7 | Graph editor | In progress. A shared graph document supports edits, bounded undo/redo, canonical saves and external change detection. VeyraUI chrome and the GPU canvas are pending. |
| 8 | Object and type system | Pending. Extend existing ownership, lifecycle and reflection. |
| 9 | Advanced language | Pending. Verify both backends. |
| 10 | Concurrency | Pending. Use existing engine job scheduling and cancellation boundaries. |
| 11 | Structural reload | Pending. Migrate compatible fields after quiescence and reject unsafe changes. |
| 12 | Debugging and tooling | Pending. Share source maps across backends. |
| 13 | Hardening and performance | Pending. Include differential, sanitizer, release closure and large-graph measurements. |
| 14 | Engine integration and portability | In progress. Linux tests exercise scene-serialized actor lifecycle and generated native gameplay. Integrated editor play, a graphical package and non-Linux validation are pending. |

## First source checkpoint

- Kept graph records separate from layout and made all asset-local IDs nonzero unsigned 64-bit values. Edges identify pins by ID. Ordered maps and sorted edges canonicalize the currently unordered record types. Future order-sensitive data, such as function parameter order, requires explicit semantic positions.
- Snapshots are structural. Source validation catches malformed syntax, duplicate IDs, dangling same-graph edges, direction violations and multiple connections to single-link pins. The compiler will own type checking, missing inputs, control flow and semantic validation.
- The CLI uses one project description, `.bfproj`, with `.bf` logic and optional `.bflayout` position records. The v1 prototype source implicitly identifies a class. Schema v2 explicitly distinguishes classes from libraries. Unknown versions fail on read. Canonicalization prints to standard output.
- File paths use UTF-8 in project records. The authoring index deduplicates canonical file paths and rejects duplicate asset IDs. The FNV-1a fingerprint is for quick source comparison. A future content-addressed cache must verify full source, dependency and toolchain identity.
- On Linux SDL3 Development and GCC 16, the existing build first passed both foundation tests. `cmake --build Build --target bitforge BitForgeScriptSourceTest --parallel 4` succeeded using the existing CMake 3.31.6 binary. `ctest --test-dir Build --output-on-failure` passed all four tests. The source test checks canonical round trips, layout fingerprint separation, ID persistence, migration, malformed inputs and project discovery.
- The sandboxed baseline editor smoke exited 134 after failing SDL3 Wayland initialization and Vulkan device enumeration. The same preexisting editor passed on desktop Wayland with sandbox restrictions lifted. The Vulkan device was an NVIDIA GeForce RTX 4070 Laptop GPU and device creation took 146 ms. Lua loaded `physics_test.wiscene` as entity 1, skipped 120 updates and sampled the next 300 uncapped frame intervals. This warm-cache run recorded a 4.203 ms median, an 8.409 ms p95, and a 895,112 KiB sampled peak RSS. The editor exited 0. One run establishes a reference for this configuration. Scripting graph performance remains unmeasured.
- `git ls-remote origin refs/heads/master` verified `3806f8a` at the BitForge fork using SSH with the system proxy configuration bypassed via `ssh -F /dev/null -o BatchMode=yes`. The default SSH configuration reported bad ownership or permissions on `/etc/ssh/ssh_config.d/20-systemd-ssh-proxy.conf`. The known Wicked Engine upstream remote remains configured.

Next, lower the sample function into semantic and typed control-flow IR, with source mapping and explicit integer semantics. Introduce typed engine binding descriptors while developing the first executable VM example so the pipeline exercises the actual gameplay registry.

## Typed compiler, bytecode and first native package

- Added source-to-semantic resolution and block-based control-flow IR. Supported operations include entry parameters, initialized locals, assignment, checked i32 arithmetic, boolean comparison, branch, return, recursive calls and registered actor commands. Pure expressions evaluate left to right, may reuse a result within one block and reread locals across execution blocks. Safe literal expressions can be folded. Faulting arithmetic retains its execution point and source IDs. The compiler rejects unsupported features at compile time.
- The register VM checks block starts, source maps, signatures, native bindings, register assignment and types before execution. Calls allocate independent frames with bounded live slots and surface faults with source IDs. The Development and Release native samples use generated C++20 and link the engine without the scripting compiler or VM.
- The initial engine binding adapter exports explicit receiver types from a frozen `wi::gameplay::TypeRegistry`. It resolves the actual scene handle and checks the expected receiver type before calling through `ObjectRuntime`. Legacy boolean callback results represent success/failure. Registered actor callbacks must not unwind through the legacy engine boundary.
- `ctest --test-dir Build --output-on-failure` and the equivalent Release command under `Build/Release` passed 7/7 each. Debug with ASan and UBSan passed 7/7 under `ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1`. The tests check golden IR, invalid types, data cycles, missing execution links, malformed bytecode, recursion and limits, checked arithmetic, scene actor mutation and stale receivers. The differential test compares value, failure and source position over 250 seeded inputs to two fixed graphs.
- Built `BitForgePackageNativeDemo` in the Development and Release trees. Both installed executables ran from `/tmp` and reported answer 42, sum 45, factorial 3628800 and actor speed 2. Each package contained the executable and the two upstream notices. The Linux audit found generated actor code in the executable and no compiler or VM symbols or scripting tooling dependencies. These headless packages use the installed SDL3 runtime.
- Build and usage commands are in `Samples/BitForgeScripting/README.md`. The sample package currently uses the CMake compiler and a fixed sample entry point. Project-selected toolchains, build settings, asset registration and scene persistence still need integration. Random graph generation, performance comparisons and final production closure remain future verification.

## Linux Debug body replacement

- `BitForgeScriptDebug` uses the existing engine worker pool to launch the configured C++ compiler for affected bodies. Manual compile validates the whole semantic snapshot and atomically installs bytecode for pending bodies at the owner's update boundary. Native calls between functions route through the same captured table, allowing an unchanged native caller to invoke an edited bytecode callee. Native-only mode holds publication until native code is ready. Interpreted-only mode skips the external toolchain.
- The private Linux patch protocol carries stable function IDs and scalar arguments without ownership transfer. The loader checks ABI, generation and exact exported function membership. Replacement rejects function signature or identity changes during play. Active invocations retain their original snapshot and module while newer calls see the replacement. Failed source or current native compilation clears targets and stops the session.
- The test drove a scene actor through the registered native command, changed a body from 42 to 7 while the native caller stayed native, superseded two in-flight generations and restored the source before another manual compile. It also held a native frame open through replacement and stop, and verified it returned the old value before the module was released.
- LeakSanitizer caught retained owning captures in the engine's fixed-size job callable and the cancellation check found assembler artifacts outside the patch directory. Jobs now capture a trivial pointer with ownership living in the session until the engine context completes. Each external compiler gets its own process group and workspace, including its intermediate files.
- `ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir Build/Debug --output-on-failure` passed 8/8 tests. The run used a dedicated temporary root, which was empty afterward. The Release package was rebuilt after the Debug changes and the Release suite passed 7/7, including the native dependency check.
- Pending work includes editor play wiring, asset-backed lifecycle entry points, object and suspended-frame migration, full ABI and toolchain fingerprinting, abandoned workspace recovery and separate source/object caches. Tests used Linux GCC and single-config CMake. Frame-time and compile latency have not been benchmarked.

## Archived actor events and authoring transactions

- Registered the separate `actor_scripts` component in the scene's existing versioned ECS library. It stores asset and event graph IDs for start, update and stop. The compiler accepts scene-bound event graphs with a void signature and no parameters in the current slice. The native emitter generates the event entry adapter for the project.
- `ScriptWorld` resolves all configured event IDs before starting callbacks. It tracks loaded scene actors through the existing runtime and leaves ownership in the scene. The Debug test saved and reopened a `.wiscene`, rejected an unresolved entry before side effects, and used bytecode for start and the native patch for update in the same play scene. Stop ran once, and a subsequent compile failure stopped event delivery. The authored scene remained unchanged.
- The headless native sample ran start, update and stop on an archive-loaded play scene. Its actor speed reached 4 through three registered engine calls. The authored scene stayed at speed 1. The sample uses the generated event adapter and production scene runtime.
- `GraphDocument` adds source and layout transactions for creation, moves, node removal, wires and defaults. Its tests cover stable IDs, undo/redo, file round trips, external edits and layout-only saves that preserve the source file and its timestamp. Invalid intermediate values remain editable and report source diagnostics when explicitly compiled.
- Focused sanitizer Debug passed 9/9 using `ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1`, with an empty test temporary root afterward. Linux Development and Release passed 8/8 each. Their installed native samples reported answer 42, sum 45, factorial 3628800 and actor speed 4. Both installed samples passed the ELF symbol and dependency audit.
- A temporary VeyraUI host probe built the supplied runtime sources alone, emitted seven draw commands and activated a retained button with pointer events. This identifies the trackable runtime subset for editor chrome. The future editor adapter should consume these commands through the existing graphics path and leave the graph canvas in its own renderer. The root reference tree remains untouched.
- See `Content/Documentation/BitForge-Scripting.md` for engine ownership, lifecycle ordering, exceptions, and backend boundaries. Remaining work includes editor play orchestration, VeyraUI integration, graph canvas, authoring asset registration and the advanced compiler/runtime packages.
- Rebuilt the Development editor and ran the existing SDL3 Wayland/Vulkan Lua and Jolt smoke on the NVIDIA RTX 4070 Laptop GPU. The physics integration reported 4 passed and 0 failed, then exited 0. The scene/frame probe loaded the physics scene and timed out at 15 seconds on its first attempt. With a 45-second timeout it completed all 300 samples and exited 0, recording a 49.974 ms median, 50.830 ms p95 and 896,348 KiB sampled peak RSS. The desktop reported a locked session. As an environmental control, the existing pre-change Release editor under the same lock and scene reported a 49.969 ms median, 50.799 ms p95 and 901,792 KiB peak RSS. The locked runs cannot be used as a matched comparison with the earlier unlocked session or to assess graph rendering performance.
