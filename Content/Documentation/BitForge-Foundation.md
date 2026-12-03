# BitForge Engine foundation and scripting readiness

This document records the Linux baseline and the current foundation work for the BitForge fork of Wicked Engine. The work preserves upstream scene formats, APIs, Lua, and existing engine subsystems. It does not add BitForge Scripting or VeyraUI.

## Build and validation record

| Check | Result |
| --- | --- |
| Baseline, unmodified engine and editor | Linux CMake/Ninja, `RelWithDebInfo`, C++17, SDL2, GCC 16.2, CMake 3.31.6: 357 build steps succeeded. |
| Baseline environment | Vulkan 1.4.350, NVIDIA GeForce RTX 4070 Laptop; OpenImageDenoise 2.x was unavailable and disabled. |
| Baseline startup | Vulkan device initialization completed; engine initialization took 26.726 seconds on a cold shader cache. The process was timed out after 30 seconds; no reliable frame-time or memory sample was captured. |
| Foundation build | Linux CMake/Ninja, `RelWithDebInfo`, C++20, SDL3, static library, editor and focused tests built in `./Build`. |
| Focused tests | `CustomShaderLifecycleTest` and `GameplayFoundationTest`: 2/2 passed. |
| SDL3 editor, render, input, and Lua | Editor launched on Vulkan. A window capture showed the loaded `physics_test.wiscene` rendered in the viewport. Injecting the Home key opened the backlog UI. Temporary startup scripts executed in both checks. |
| SDL3 physics regression | Existing `Content/scripts/runtime_test/physics_integration_test.lua`: three `gravity01.lua` runs and one `gravity02.lua` run all passed (4 passed, 0 failed). |
| SDL3 startup timing | Initial cold shader-cache initialization took 27.825 seconds. A later warm-cache run initialized the engine in 448 ms. These are startup observations, not frame-time measurements. |
| SDL2 fallback validation | A second C++20 `RelWithDebInfo` build under `./Build/SDL2` built `BitForgeEditor`, `Template_Linux`, and both focused tests; CTest passed 2/2. A warm-cache Vulkan smoke run executed Lua and requested the physics scene. Initialization took 381 ms; process RSS was 1,263,448 KiB about 9 seconds after launch while the scene was loaded. |
| SDL2 physics regression | The same Lua/Jolt integration script passed all four cases: 4 passed, 0 failed. |
| OBJ importer | An isolated smoke executable initialized Vulkan and called the existing editor OBJ importer on `Content/models/cube.obj`. It produced 1 object, 1 mesh, and 36 indices. The scene lacks the optional `cube2.mtl`, so the importer emitted its documented missing-material warning and used its default material. |
| Release | Linux SDL3 C++20 `Release` built the editor, Linux template and both focused tests. CTest passed 2/2. The editor ran the Lua/Jolt integration script on native Wayland, reported 4 passed and 0 failed, and exited with status 0. |
| Debug sanitizers | Linux SDL3 C++20 `Debug` built the editor, engine and focused tests with ASan+UBSan. CTest passed 2/2 with leak detection enabled. The editor scene smoke found a zero-byte soft body upload with null pointers. After guarding the upload, the editor smoke exited with status 0 with UBSan set to halt on error and leak detection disabled. The separate leak check reported the shutdown leaks described below. |
| Sample builds | The rebranded graphical `Tests` sample built with SDL3 and SDL2. `Example_ImGui_Docking` built with SDL2. |
| IPO/LTO | Linux SDL3 C++20 `RelWithDebInfo` engine and gameplay test built with `WICKED_ENABLE_IPO=ON`; CTest passed 2/2. |
| Shared library | The optional Linux SDL3 shared-engine configuration linked successfully after correcting the PIC default for `WICKED_DYNAMIC_LIBRARY=ON`. |
| Matched performance | See the SDL2 comparison below for warm initialization, frame intervals and peak process RSS. |

Linux SDL3 is the preferred and validated configuration, and the final SDL2 fallback also builds and passes focused tests. A first desktop-wide X11 capture returned a black compositor surface; direct capture of the editor's X11 window confirmed the rendered scene. Windows, Apple/Metal, iOS, and console project files were retained and adjusted for C++20 where applicable, but were not built in this Linux environment. Existing C++20 compiler warnings include deprecated implicit `this` capture in editor lambdas; they did not prevent the Linux builds.

### Matched SDL2 comparison

Both editors used Linux `RelWithDebInfo`, SDL2/X11, Vulkan, the same 1280×720 graphics settings, warm shader caches, and `Content/models/physics_test.wiscene`. A temporary Lua startup script loaded the scene, disabled the frame rate cap, skipped 120 updates, sampled the next 300 frame intervals using `getDeltaTime()`, and requested exit. Peak process RSS was sampled from Linux `VmHWM` every 100 ms. Initialization time comes from the engine log. These measurements describe the editor on one machine and scene.

| Median across three runs | Upstream baseline (`25e3549`) | BitForge |
| --- | ---: | ---: |
| Warm initialization | 492 ms | 457 ms |
| Median frame interval | 4.188 ms | 4.174 ms |
| 95th percentile frame interval | 8.385 ms | 6.354 ms |
| Sampled peak RSS | 909,256 KiB | 902,748 KiB |

All six runs loaded the scene and reported 300 intervals. The median frame interval and peak RSS remained within 1% of baseline. The slowest intervals varied between runs, and compilation or debugging also ran during part of this comparison, so the tail timings do not establish a performance improvement.

**Known Linux shutdown issues.** After collecting the measurements, the X11 run sometimes reported allocator corruption on exit. This occurred on the unmodified SDL2 baseline and on BitForge with both SDL2 and SDL3. A debugger captured the abort inside `libGLX_nvidia` during an SDL2 fork run on NVIDIA driver 615.78.08, even though rendering used Vulkan. This identifies the stack at detection, and the origin of the corruption is unresolved. The affected samples were collected before exit. SDL3 Development on native Wayland completed the same scene smoke test with exit status 0. With leak detection enabled, the sanitizer Debug editor reported 956,476 bytes in 271 allocations on exit. Stacks include NVIDIA libraries, FAudio reverb setup, and Vulkan command list storage. The focused tests have clean LeakSanitizer runs. Full editor shutdown cleanup remains separate work.

## Lifecycle and update order

- `WickedEngine/wiApplication.cpp`: `Application::Initialize()` begins asynchronous initializer work. The run loop displays its loading/splash path while initialization is incomplete. After engine initialization it runs the startup Lua file once, processes input and events, updates the active render path, and renders/presents. Per-frame logic includes path `PreUpdate`, fixed updates, `Update(dt)`, and path `Update`/`PostUpdate` work. `ActivatePath()` stops the old path before starting the new one.
- `WickedEngine/wiInitializer.cpp`: initializes engine subsystems and exposes the async initialization entry point. Keep future scripting registration after prerequisites are ready and before script-driven gameplay starts; shutdown must stop gameplay callbacks before scene and subsystem teardown.
- `Editor/main_SDL3.cpp` dispatches SDL events and calls `Editor::Exit()` on quit. After the loop, it shuts down jobs and deinitializes audio before the SDL owner leaves scope. Place future gameplay shutdown after the final update and before its scene or job dependencies are torn down.
- `WickedEngine/wiRenderPath3D.cpp` and `WickedEngine/wiScene.cpp`: a 3D path updates its scene. Scene update runs script-component callbacks before the later scene/render update systems.
- `WickedEngine/wiScene.h`: `Scene` owns component libraries, including the new `gameplay_actors` library. It is the owner of entities and gameplay component storage.
- `WickedEngine/wiLua.cpp`, `WickedEngine/wiLua_Globals.cpp`, `WickedEngine/wiScene_BindLua.cpp`: existing Lua VM, globals, and scene bindings remain the current script integration. Existing scripts and serialized script components are preserved.

## ECS, ownership, and serialization

`WickedEngine/wiECS.h` defines `wi::ecs::Entity` as a 64-bit identifier allocated monotonically from an atomic counter; the ECS does not recycle IDs or encode generations. Component managers use dense component storage with entity-to-index lookup. A `ComponentLibrary` identifies serialized component types by name and version; unknown component types can be skipped for compatibility. `Scene::Entity_Remove()` removes the entity's components and recursively handles its hierarchy. Entity serialization remaps persistent IDs through `EntitySerializer`.

Gameplay foundation ownership remains deliberately narrow:

- `wi::scene::Scene` owns entities and `ActorComponent` values. The component is registered in the existing scene `ComponentLibrary` as `bitforge::scene::Scene::gameplay_actors`, version 2, and uses the existing scene archive path. Version 2 adds serialized `health` (`i32`), `enabled` (`bool`), `score` (`u32`), `multiplier` (`f64`), `lifetime_ticks` (`i64`), and `flags` (`u64`) fields; version-1 archives retain their original `type_id` and `move_speed` layout and load the new fields with defaults.
- `wi::gameplay::ObjectRuntime` owns only runtime-scoped handle slots and lifecycle bookkeeping. It holds non-owning pointers to its `Scene` and frozen `TypeRegistry`, so it must not outlive either.
- `ObjectHandle` contains a slot index, generation, and runtime ID. Destroying an actor, observing scene removal, or reusing a slot invalidates stale handles. A handle from another runtime cannot resolve.
- `SceneEntityHandle` pairs the monotonic ECS entity ID with the runtime ID. `TrackEntity()` and `ResolveEntity()` reject other worlds and entities no longer present in any registered component manager; IDs are not recycled by the current ECS.
- `ObjectRuntime::QueryEntities()` enumerates the deduplicated, entity-ID-sorted union of registered component managers and applies bounded all-of/none-of filters by the managers' serialization keys. It counts all matches while writing only the output span's capacity. Entities with no components are not enumerable, and all access is owner-thread-only.
- `ObjectRuntime` captures its creator thread as the scene owner. Handle resolution, actor creation/destruction, reflected access, invocation and lifecycle entry points reject calls from other threads; its destructor must also run on the owner thread. Registry mutation is startup-only; after `Freeze()`, descriptor lookup is read-only.
- Lifecycle callbacks run synchronously. Queue runtime creation, removal and lifecycle requests for dispatch after the current callback. Remove actors through `DestroyActor()` before discarding their ECS data when a stop callback is required. External removal invalidates lookup as soon as the actor component is absent.
- The registry uses explicit stable FNV-1a IDs and rejects duplicate type/property/function IDs or names. Register the type first, then add properties and functions through the validating registration methods. Reflected scalar properties carry explicit type metadata for `bool`, `i32`, `f32`, `u32`, `f64`, `i64`, and `u64`, alongside native function callbacks. `ObjectRuntime` checks property type, handle generation, runtime identity, and thread affinity before access.
- Runtime handles and lifecycle state are not serialized. Persist stable scene entity/component data, then recreate runtime handles after loading.

### Native registered class inheritance prototype

`TypeRegistry` accepts named module callbacks through `RegisterModule()`. Each callback runs against a staged registry copy, so a rejected callback or failed member registration leaves no partial types behind. Modules have stable IDs and unique names, cannot be nested, and must register before `Freeze()`. `RegisterExampleActorType()` remains as a compatibility helper and registers the built-in actor component module.

`TypeRegistry` supports a single registered native base type. Register the base first, then set the derived descriptor's `base_type` and `cast_base` adapter. The adapter converts the derived component pointer to its immediate base pointer. Inheritance is bounded to 64 registered types and registration rejects missing bases. Properties resolve derived-first and cannot shadow an inherited ID or name. Registered function overrides keep the same stable ID and name; lookup selects the nearest declaration. `ObjectRuntime` checks that an expected receiver type is an ancestor, obtains the owning component view through the adapter chain, and only then calls a property/function binding. Component-oriented functions receive that adjusted pointer; the existing scene/entity callback form remains supported.

The registered descriptor is non-owning. The actual component must be owned by the `Scene` or by a scene-lifetime adapter, and each returned pointer is borrowed only for the synchronous owner-thread callback. `CreateActor()` and `TrackActor()` reject a type whose component getter fails. The callback code and cast adapters must outlive the frozen registry. Start and update callbacks run base-to-derived; stop runs derived-to-base. All three remain synchronous and nonthrowing. Do not retain component pointers or mutate/destroy an actor during a callback; queue structural changes for a safe point.

`ExportActorBindings()` can export inherited properties and functions for explicitly selected derived receiver IDs. Class source metadata may declare `native_base=<canonical type ID>` alongside `base_class`; visual children inherit that registered type unless they select a registered native subtype. `ExportProjectActorBindings()` validates the mapping and exports the receiver chain. The graph editor accepts a registered native type name or stable ID; its current registry includes the built-in actor type. The CLI also registers the built-in actor type; game-specific module registration is pending. The lifecycle backend carries the effective mapping into `ScriptWorld`, which validates actor handles at startup and before each event. `ActorBinding` enforces the same requirement for reflected host calls. The graph compiler does not generate visual C++ subclasses or dispatch C++ virtual overrides. Interfaces and arbitrary C++-to-script calls remain unsupported. `GameplayFoundationTest` checks base pointer adjustment, inherited scalar access, inherited/overridden function dispatch, receiver validation, missing-component rejection, stable override identity, and lifecycle order; scripting tests cover class metadata, project binding export, compatible inheritance, and rejection of incompatible actor components.

The focused test in `Samples/Tests/GameplayFoundationTest.cpp` covers transactional module registration and rollback, duplicate/nested module rejection, explicit registration/freeze behavior, property reads/writes, native invocation, lifecycle callbacks, stale and cross-runtime handles, external scene removal, off-thread operation rejection, and component serialization. Development, Release, ASan/UBSan Debug, and a separate TSAN Debug configuration each passed `GameplayFoundationTest` 1/1 after adding the thread guard.

## Jobs, threads, and future script boundaries

The existing engine job system is in `WickedEngine/wiJobSystem.h` and `.cpp`. Scene and resource work already schedule jobs; keep script callbacks on the scene update thread initially. Future native functions can be marked or wrapped for deferred work only after thread-safety and scene ownership are explicit. A safe first integration path is: register native types during initialization, freeze the registry, create objects through a scene-owned runtime, dispatch lifecycle methods in scene update order, then stop and invalidate runtime objects before scene teardown.

Lua remains independent and functional. The gameplay registry has no Lua or editor dependency; a later scripting layer can adapt its lifecycle and native function calls without making the gameplay foundation own a VM. Do not let future scripts retain raw ECS component pointers across structural changes; reacquire through a validated handle on the update thread.

## Coordinate, units, and precision audit

The target specification for BitForge is right-handed, Z-up, centimeters, and double-precision world coordinates, with camera-relative GPU floats. The current engine does not match that specification consistently:

- `WickedEngine/wiScene_Components.h` initializes camera up along Y; `wiScene_Components.cpp` constructs view and perspective matrices with DirectXMath left-handed helpers (`XMMatrixLookToLH`, `XMMatrixPerspectiveFovLH`).
- `wiScene_Components.h` stores transforms and world matrices in `XMFLOAT3`/`XMFLOAT4` and `XMMATRIX`, so scene coordinates are single precision. Local composition is scale, rotation, translation.
- `WickedEngine/Jolt/Jolt.cmake` enables Jolt double precision when `DOUBLE_PRECISION` is set. The tested default uses single precision. `WickedEngine/wiPhysics_Jolt.cpp` bridges scene `XMFLOAT3` positions and weather gravity into Jolt vectors, so enabling the Jolt option alone would still leave the scene in single precision.
- The current scene has meter conventions at some boundaries. The FBX importer sets `target_unit_meters = 1.0f` while its target axis conversion is commented out. `ModelImporter_GLTF.cpp` uses `FlipZAxis()` on import and export to convert handedness and adjusts triangle winding. The OBJ importer reads vertex coordinates directly. WISCENE stores engine coordinates, so asset metadata and format versioning matter for any future migration to centimeters.
- `wiRenderer.cpp` consumes the scene's float transforms and camera eye. A large world path would need to subtract the camera origin in double precision before feeding float transforms to the GPU. Jolt gravity is passed from scene weather in the current scene convention.

Do not convert existing assets or scene transforms as part of this foundation task. Preserve current content compatibility. For a later migration, define canonical double-precision world coordinates at a scene/physics boundary; convert to camera-relative floats for rendering; specify explicit handedness, up-axis, and centimeter conversion at each importer/exporter; and migrate/version serialized scenes with round-trip and physics tests. Validate Jolt's coordinate convention against scene transforms before changing the adapter.

## Future scripting build boundary

The current CMake foundation keeps the legacy engine's exception policy target-local and permits future BitForge-owned targets to opt into exceptions. Debug may later host bytecode interpretation and native hot swapping. Development (`RelWithDebInfo`) and Release must compile BitForge scripts to native ahead-of-time code only and must not ship a BitForge interpreter or patch infrastructure. None of those scripting mechanisms is implemented here. Existing Lua remains as the current engine integration in every configuration until a later migration is functional.

## Retain, extend, replace, implement

| Area | Direction | Reason |
| --- | --- | --- |
| Renderer, Vulkan/DirectX 12/Metal paths, materials, shaders | Retain and extend | Existing mature rendering and asset pipelines are central; BitForge-specific renderer changes should follow measured requirements. |
| ECS, scene hierarchy, component serialization | Retain and extend | Scene compatibility and broad editor integration outweigh replacing the ECS; layer validated runtime handles on top. |
| Jolt physics adapter | Retain, then extend at explicit world-coordinate boundaries | Physics works, but scene float and target double-precision conventions need a planned migration. |
| Job system, resource manager, audio, animation, terrain, importers | Retain and extend | These provide broad existing functionality; audit threading and coordinate conversion as each feature is integrated. |
| Editor | Retain and rebrand | The editor already exercises engine systems and import workflows; new scripting UI should wait for runtime semantics. |
| Lua | Retain during transition | Existing scripts remain useful and must keep working until a later BitForge Scripting implementation reaches parity. |
| Gameplay handles and native registration | Implemented as a small foundation; native single inheritance prototyped | Adds safe generational runtime lookup and explicit native metadata without introducing a competing ECS or language runtime. Graph-class binding, interfaces, generated subclasses, and cross-language virtual dispatch remain pending. |
| BitForge Scripting compiler, VM, hot swapping, graph editor, VeyraUI | Defer | Explicitly outside this preparation scope. |

## Remaining verification

Build the Visual Studio and Xcode projects on their native hosts before claiming support there. Plan the coordinate and precision changes as a versioned migration.
