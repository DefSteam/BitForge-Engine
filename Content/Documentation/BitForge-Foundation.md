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
| Release | Linux SDL3 C++20 `Release` built the editor, Linux template, and both focused tests; CTest passed 2/2. |
| Debug sanitizers | Linux SDL3 C++20 `Debug` built the engine and focused tests with ASan+UBSan; CTest passed 2/2 with leak detection enabled. |
| IPO/LTO | Linux SDL3 C++20 `RelWithDebInfo` engine and gameplay test built with `WICKED_ENABLE_IPO=ON`; CTest passed 2/2. |
| Shared library | The optional Linux SDL3 shared-engine configuration linked successfully after correcting the PIC default for `WICKED_DYNAMIC_LIBRARY=ON`. |
| Memory/performance | The SDL2 RSS sample has no comparable baseline. No reliable frame-time sample or matched baseline/final performance comparison was obtained, so no performance claim is made. |

Linux SDL3 is the preferred and validated configuration, and the final SDL2 fallback also builds and passes focused tests. A first desktop-wide X11 capture returned a black compositor surface; direct capture of the editor's X11 window confirmed the rendered scene. Windows, Apple/Metal, iOS, and console project files were retained and adjusted for C++20 where applicable, but were not built in this Linux environment. Existing C++20 compiler warnings include deprecated implicit `this` capture in editor lambdas; they did not prevent the Linux builds.

## Lifecycle and update order

- `WickedEngine/wiApplication.cpp`: `Application::Initialize()` begins asynchronous initializer work. The run loop displays its loading/splash path while initialization is incomplete. After engine initialization it runs the startup Lua file once, processes input and events, updates the active render path, and renders/presents. Per-frame logic includes path `PreUpdate`, fixed updates, `Update(dt)`, and path `Update`/`PostUpdate` work. `ActivatePath()` stops the old path before starting the new one.
- `WickedEngine/wiInitializer.cpp`: initializes engine subsystems and exposes the async initialization entry point. Keep future scripting registration after prerequisites are ready and before script-driven gameplay starts; shutdown must stop gameplay callbacks before scene and subsystem teardown.
- `WickedEngine/wiRenderPath3D.cpp` and `WickedEngine/wiScene.cpp`: a 3D path updates its scene. Scene update runs script-component callbacks before the later scene/render update systems.
- `WickedEngine/wiScene.h`: `Scene` owns component libraries, including the new `gameplay_actors` library. It is the owner of entities and gameplay component storage.
- `WickedEngine/wiLua.cpp`, `WickedEngine/wiLua_Globals.cpp`, `WickedEngine/wiScene_BindLua.cpp`: existing Lua VM, globals, and scene bindings remain the current script integration. Existing scripts and serialized script components are preserved.

## ECS, ownership, and serialization

`WickedEngine/wiECS.h` defines `wi::ecs::Entity` as a 64-bit identifier allocated monotonically from an atomic counter; the ECS does not recycle IDs or encode generations. Component managers use dense component storage with entity-to-index lookup. A `ComponentLibrary` identifies serialized component types by name and version; unknown component types can be skipped for compatibility. `Scene::Entity_Remove()` removes the entity's components and recursively handles its hierarchy. Entity serialization remaps persistent IDs through `EntitySerializer`.

Gameplay foundation ownership remains deliberately narrow:

- `wi::scene::Scene` owns entities and `ActorComponent` values. The component is registered in the existing scene `ComponentLibrary` as `bitforge::scene::Scene::gameplay_actors`, version 1, and uses the existing scene archive path.
- `wi::gameplay::ObjectRuntime` owns only runtime-scoped handle slots and lifecycle bookkeeping. It holds non-owning pointers to its `Scene` and frozen `TypeRegistry`, so it must not outlive either.
- `ObjectHandle` contains a slot index, generation, and runtime ID. Destroying an actor, observing scene removal, or reusing a slot invalidates stale handles. A handle from another runtime cannot resolve.
- `ObjectRuntime` and its lifecycle entry points are main/update-thread-only. Do not call them concurrently with scene mutation or from worker jobs. Registry mutation is startup-only; after `Freeze()`, descriptor lookup is read-only.
- The registry uses explicit stable FNV-1a IDs and rejects duplicate type/property/function IDs or names. Current reflective access intentionally supports only float properties and a native function callback.
- Runtime handles and lifecycle state are not serialized. Persist stable scene entity/component data, then recreate runtime handles after loading.

The focused test in `Samples/Tests/GameplayFoundationTest.cpp` covers explicit registration/freeze behavior, property reads/writes, native invocation, lifecycle callbacks, stale and cross-runtime handles, external scene removal, and component serialization.

## Jobs, threads, and future script boundaries

The existing engine job system is in `WickedEngine/wiJobSystem.h` and `.cpp`. Scene and resource work already schedule jobs; keep script callbacks on the scene update thread initially. Future native functions can be marked or wrapped for deferred work only after thread-safety and scene ownership are explicit. A safe first integration path is: register native types during initialization, freeze the registry, create objects through a scene-owned runtime, dispatch lifecycle methods in scene update order, then stop and invalidate runtime objects before scene teardown.

Lua remains independent and functional. The gameplay registry has no Lua or editor dependency; a later scripting layer can adapt its lifecycle and native function calls without making the gameplay foundation own a VM. Do not let future scripts retain raw ECS component pointers across structural changes; reacquire through a validated handle on the update thread.

## Coordinate, units, and precision audit

The target specification for BitForge is right-handed, Z-up, centimeters, and double-precision world coordinates, with camera-relative GPU floats. The current engine does not match that specification consistently:

- `WickedEngine/wiScene_Components.h` initializes camera up along Y; `wiScene_Components.cpp` constructs view and perspective matrices with DirectXMath left-handed helpers (`XMMatrixLookToLH`, `XMMatrixPerspectiveFovLH`).
- `wiScene_Components.h` stores transforms and world matrices in `XMFLOAT3`/`XMFLOAT4` and `XMMATRIX`, so scene coordinates are single precision. Local composition is scale, rotation, translation.
- `WickedEngine/Jolt/Jolt.cmake` enables Jolt double precision, but `WickedEngine/wiPhysics_Jolt.cpp` bridges scene `XMFLOAT3` positions and `XMFLOAT3` weather gravity into Jolt vectors. This does not make the scene world double precision.
- `Editor/ModelImporter_FBX.cpp` contains an unimplemented/commented axis conversion area. Import/export unit and handedness handling therefore needs a measured audit per importer and format before changing behavior.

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
| Gameplay handles and native registration | Implemented as a small foundation | Adds safe generational runtime lookup and explicit native metadata without introducing a competing ECS or language runtime. |
| BitForge Scripting compiler, VM, hot swapping, graph editor, VeyraUI | Defer | Explicitly outside this preparation scope. |

## Remaining verification

Before claiming broader platform or performance readiness, build the final SDL2 fallback and the Visual Studio/Xcode projects on their native hosts, exercise visible scene rendering and input, simulate physics, test representative model imports, and collect frame-time and resident-memory samples using the same scene and build settings for baseline and final versions. Resolve the current Z-up/right-handed/centimeter/double-precision mismatch through a separately scoped, versioned migration.
